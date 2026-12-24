#include "net/web.h"
#include <ArduinoJson.h>
#include <atomic>
#include <math.h>
#include <mutex>
#include <set>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "app_config.h"
#include "names.h"
#include "esp_app_desc.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "net/ota.h"
#include "net/wifi.h"
#include "storage.h"
#include "sysinfo.h"

static const char* TAG = "web";
extern const uint8_t index_gz_start[] asm("_binary_index_html_gz_start");
extern const uint8_t index_gz_end[] asm("_binary_index_html_gz_end");

namespace {
httpd_handle_t server = nullptr;
WebDeps deps;
std::mutex wsMu;
std::set<int> previewFds;
std::atomic<int> inflight{0};

const char* kDirs[] = {"scripts", "frames", "www"};
bool validDir(const std::string& d) {
    for (const char* k : kDirs) if (d == k) return true;
    return false;
}

esp_err_t sendJson(httpd_req_t* req, const std::string& body, const char* status = "200 OK") {
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, body.data(), body.size());
}

esp_err_t sendError(httpd_req_t* req, const char* status, const std::string& msg) {
    JsonDocument d;
    d["error"] = msg;
    std::string s;
    serializeJson(d, s);
    return sendJson(req, s, status);
}

bool readBody(httpd_req_t* req, std::string& out, size_t maxLen) {
    if (req->content_len > maxLen) return false;
    out.resize(req->content_len);
    size_t got = 0;
    while (got < req->content_len) {
        int n = httpd_req_recv(req, &out[got], req->content_len - got);
        if (n == HTTPD_SOCK_ERR_TIMEOUT) continue;
        if (n <= 0) return false;
        got += n;
    }
    return true;
}

bool parseBody(httpd_req_t* req, JsonDocument& doc, std::string& err) {
    std::string body;
    if (!readBody(req, body, 16384)) { err = "corps trop gros ou interrompu"; return false; }
    if (deserializeJson(doc, body)) { err = "JSON invalide"; return false; }
    return true;
}

const char* kindName(AnimKind k) { return k == AnimKind::Native ? "native" : k == AnimKind::Lua ? "lua" : "frames"; }
const char* typeName(ParamType t) {
    switch (t) {
        case ParamType::Float: return "float";
        case ParamType::Int: return "int";
        case ParamType::Bool: return "bool";
        case ParamType::Color: return "color";
        default: return "choice";
    }
}

// ---------- /api/info, /api/state
esp_err_t hInfo(httpd_req_t* req) {
    JsonDocument d;
    const esp_app_desc_t* app = esp_app_get_description();
    uint32_t flash = 0;
    esp_flash_get_size(nullptr, &flash);
    d["version"] = app->version;
    d["build"] = std::string(app->date) + " " + app->time;
    d["idf"] = app->idf_ver;
    d["flashSize"] = flash;
    d["freeHeap"] = heap_caps_get_free_size(MALLOC_CAP_8BIT);
    d["minFreeHeap"] = heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT);
    d["fsTotal"] = fsTotal();
    d["fsUsed"] = fsTotal() - fsFree();
    d["imu"] = deps.sensors.imu && deps.sensors.imu().present ? "mpu6050" : "absent";
    d["mic"] = deps.sensors.audio && deps.sensors.audio().present ? "ok" : "absent";
    d["bootCount"] = sysBootCount();
    d["resetReason"] = sysResetReason();
    std::string s;
    serializeJson(d, s);
    return sendJson(req, s);
}

esp_err_t hState(httpd_req_t* req) {
    const RenderSnapshot snap = renderSnapshot();
    const CubeConfig cfg = appConfigGet();
    JsonDocument d;
    d["anim"] = snap.anim;
    d["fps"] = snap.fps;
    d["currentmA"] = snap.mA;
    d["brightness"] = cfg.led.brightness;
    d["maxCurrentA"] = cfg.led.maxmA / 1000.0;
    d["playlist"] = snap.playlist;
    d["error"] = snap.lastError;
    std::string s;
    serializeJson(d, s);
    return sendJson(req, s);
}

// ---------- /api/config
esp_err_t hConfigGet(httpd_req_t* req) { return sendJson(req, configToJson(appConfigGet())); }

esp_err_t hConfigPost(httpd_req_t* req) {
    std::string body, err;
    if (!readBody(req, body, 16384)) return sendError(req, "400 Bad Request", "corps trop gros");
    if (!appConfigUpdate(body, err)) return sendError(req, "400 Bad Request", err);
    return sendJson(req, configToJson(appConfigGet()));
}

// ---------- /api/animations, /api/animation, /api/params
esp_err_t hAnimations(httpd_req_t* req) {
    const RenderSnapshot snap = renderSnapshot();
    JsonDocument d;
    d["current"] = snap.anim;
    JsonArray list = d["list"].to<JsonArray>();
    for (const AnimInfo& a : snap.list) {
        JsonObject o = list.add<JsonObject>();
        o["id"] = a.id;
        o["kind"] = kindName(a.kind);
    }
    JsonArray params = d["params"].to<JsonArray>();
    for (const ParamDef& p : snap.params) {
        JsonObject o = params.add<JsonObject>();
        o["name"] = p.name;
        o["type"] = typeName(p.type);
        o["min"] = p.min;
        o["max"] = p.max;
        o["def"] = p.def;
        if (!p.choices.empty()) {
            JsonArray c = o["choices"].to<JsonArray>();
            for (const std::string& s : p.choices) c.add(s);
        }
    }
    JsonObject values = d["values"].to<JsonObject>();
    for (const auto& kv : snap.values) values[kv.first] = kv.second;
    std::string s;
    serializeJson(d, s);
    return sendJson(req, s);
}

ParamValues paramsFrom(JsonVariantConst v) {
    ParamValues out;
    for (JsonPairConst kv : v.as<JsonObjectConst>())
        if (kv.value().is<double>() || kv.value().is<long>() || kv.value().is<bool>()) out[kv.key().c_str()] = kv.value().as<double>();
    return out;
}

esp_err_t hAnimationPost(httpd_req_t* req) {
    JsonDocument d;
    std::string err;
    if (!parseBody(req, d, err)) return sendError(req, "400 Bad Request", err);
    const std::string id = d["id"] | "";
    bool known = false;
    for (const AnimInfo& a : renderSnapshot().list) known |= a.id == id;
    if (!known) return sendError(req, "404 Not Found", "animation inconnue : " + id);
    ParamValues pv = paramsFrom(d["params"]);
    renderPost([id, pv](AnimManager& m) {
        std::string e;
        m.clearError();
        if (m.select(id, e)) for (const auto& kv : pv) m.setParam(kv.first, kv.second);
    });
    return sendJson(req, "{\"ok\":true}");
}

esp_err_t hParamsPost(httpd_req_t* req) {
    JsonDocument d;
    std::string err;
    if (!parseBody(req, d, err)) return sendError(req, "400 Bad Request", err);
    ParamValues pv = paramsFrom(d.as<JsonVariantConst>());
    renderPost([pv](AnimManager& m) { for (const auto& kv : pv) m.setParam(kv.first, kv.second); });
    return sendJson(req, "{\"ok\":true}");
}

// ---------- /api/files/<dir>[/<name>]
bool splitFilePath(httpd_req_t* req, std::string& dir, std::string& name) {
    std::string uri = req->uri;
    const size_t q = uri.find('?');
    if (q != std::string::npos) uri.resize(q);
    const std::string prefix = "/api/files/";
    if (uri.compare(0, prefix.size(), prefix) != 0) return false;
    std::string rest = uri.substr(prefix.size());
    const size_t slash = rest.find('/');
    dir = rest.substr(0, slash);
    name = slash == std::string::npos ? "" : rest.substr(slash + 1);
    return validDir(dir);
}

esp_err_t hFilesGet(httpd_req_t* req) {
    std::string dir, name;
    if (!splitFilePath(req, dir, name)) return sendError(req, "404 Not Found", "dossier inconnu");
    if (name.empty()) {
        JsonDocument d;
        JsonArray files = d["files"].to<JsonArray>();
        for (const std::string& n : listDir(("/fs/" + dir).c_str())) {
            if (n.size() > 4 && n.compare(n.size() - 4, 4, ".tmp") == 0) continue;
            struct stat st;
            JsonObject o = files.add<JsonObject>();
            o["name"] = n;
            o["size"] = stat(("/fs/" + dir + "/" + n).c_str(), &st) == 0 ? (long)st.st_size : 0L;
        }
        d["free"] = fsFree();
        d["total"] = fsTotal();
        std::string s;
        serializeJson(d, s);
        return sendJson(req, s);
    }
    if (!webValidFileName(name)) return sendError(req, "400 Bad Request", "nom de fichier invalide");
    FILE* f = fopen(("/fs/" + dir + "/" + name).c_str(), "rb");
    if (!f) return sendError(req, "404 Not Found", "fichier absent");
    httpd_resp_set_type(req, "application/octet-stream");
    static char buf[2048];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) {
        if (httpd_resp_send_chunk(req, buf, n) != ESP_OK) { fclose(f); return ESP_FAIL; }
    }
    fclose(f);
    return httpd_resp_send_chunk(req, nullptr, 0);
}

esp_err_t hFilesPut(httpd_req_t* req) {
    std::string dir, name;
    if (!splitFilePath(req, dir, name) || !webValidFileName(name)) return sendError(req, "400 Bad Request", "chemin ou nom de fichier invalide");
    const std::string path = "/fs/" + dir + "/" + name;
    struct stat st;
    const size_t existing = stat(path.c_str(), &st) == 0 ? st.st_size : 0;
    if (req->content_len + 16384 > fsFree() + existing) return sendError(req, "507 Insufficient Storage", "espace insuffisant");
    const std::string tmp = path + ".tmp";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) return sendError(req, "500 Internal Server Error", "création du fichier impossible");
    static char buf[4096];
    size_t left = req->content_len;
    while (left > 0) {
        int n = httpd_req_recv(req, buf, left < sizeof buf ? left : sizeof buf);
        if (n == HTTPD_SOCK_ERR_TIMEOUT) continue;
        if (n <= 0 || fwrite(buf, 1, n, f) != (size_t)n) {
            fclose(f);
            remove(tmp.c_str());
            return sendError(req, "400 Bad Request", "envoi interrompu ou écriture impossible");
        }
        left -= n;
    }
    if (fclose(f) != 0) { remove(tmp.c_str()); return sendError(req, "500 Internal Server Error", "écriture impossible"); }
    remove(path.c_str());
    if (rename(tmp.c_str(), path.c_str()) != 0) return sendError(req, "500 Internal Server Error", "renommage impossible");
    if (deps.filesChanged) deps.filesChanged(dir, name, false);
    return sendJson(req, "{\"ok\":true}");
}

esp_err_t hFilesDelete(httpd_req_t* req) {
    std::string dir, name;
    if (!splitFilePath(req, dir, name) || !webValidFileName(name)) return sendError(req, "400 Bad Request", "chemin invalide");
    if (remove(("/fs/" + dir + "/" + name).c_str()) != 0) return sendError(req, "404 Not Found", "fichier absent");
    if (deps.filesChanged) deps.filesChanged(dir, name, true);
    return sendJson(req, "{\"ok\":true}");
}

// ---------- divers
esp_err_t hLuaRun(httpd_req_t* req) {
    std::string src;
    if (!readBody(req, src, 32768)) return sendError(req, "400 Bad Request", "script trop gros (32 Ko max)");
    if (!deps.luaRun) return sendError(req, "501 Not Implemented", "Lua indisponible");
    const std::string err = deps.luaRun(src);
    JsonDocument d;
    d["ok"] = err.empty();
    if (!err.empty()) d["error"] = err;
    std::string s;
    serializeJson(d, s);
    return sendJson(req, s);
}

esp_err_t hTest(httpd_req_t* req) {
    JsonDocument d;
    std::string err;
    if (!parseBody(req, d, err)) return sendError(req, "400 Bad Request", err);
    renderRawTest(d["lane"] | -1, d["index"] | 0);
    return sendJson(req, "{\"ok\":true}");
}

void restartTask(void*) {
    vTaskDelay(pdMS_TO_TICKS(800));
    esp_restart();
}

esp_err_t hWifiGet(httpd_req_t* req) { return sendJson(req, wifiStatusJson()); }

esp_err_t hWifiPost(httpd_req_t* req) {
    JsonDocument d;
    std::string err;
    if (!parseBody(req, d, err)) return sendError(req, "400 Bad Request", err);
    if (!wifiSaveCredentials(d["ssid"] | "", d["pass"] | "")) return sendError(req, "400 Bad Request", "identifiants invalides");
    sendJson(req, "{\"ok\":true,\"reboot\":true}");
    xTaskCreate(restartTask, "restart", 2048, nullptr, 5, nullptr);
    return ESP_OK;
}

esp_err_t hReboot(httpd_req_t* req) {
    sendJson(req, "{\"ok\":true}");
    xTaskCreate(restartTask, "restart", 2048, nullptr, 5, nullptr);
    return ESP_OK;
}

// ---------- fichiers statiques
const char* mimeFor(const std::string& p) {
    auto ends = [&](const char* e) { size_t n = strlen(e); return p.size() >= n && p.compare(p.size() - n, n, e) == 0; };
    if (ends(".html")) return "text/html; charset=utf-8";
    if (ends(".js")) return "application/javascript";
    if (ends(".css")) return "text/css";
    if (ends(".json")) return "application/json";
    if (ends(".svg")) return "image/svg+xml";
    if (ends(".png")) return "image/png";
    if (ends(".ico")) return "image/x-icon";
    return "application/octet-stream";
}

bool sendFsFile(httpd_req_t* req, const std::string& rel) {
    for (int gz = 1; gz >= 0; gz--) {
        const std::string path = "/fs/www/" + rel + (gz ? ".gz" : "");
        FILE* f = fopen(path.c_str(), "rb");
        if (!f) continue;
        httpd_resp_set_type(req, mimeFor(rel));
        if (gz) httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
        static char buf[2048];
        size_t n;
        while ((n = fread(buf, 1, sizeof buf, f)) > 0) httpd_resp_send_chunk(req, buf, n);
        fclose(f);
        httpd_resp_send_chunk(req, nullptr, 0);
        return true;
    }
    return false;
}

esp_err_t sendEmbeddedIndex(httpd_req_t* req) {
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
    return httpd_resp_send(req, (const char*)index_gz_start, index_gz_end - index_gz_start);
}

esp_err_t hStatic(httpd_req_t* req) {
    std::string uri = req->uri;
    const size_t q = uri.find('?');
    if (q != std::string::npos) uri.resize(q);
    std::string rel = uri == "/" ? "index.html" : uri.substr(1);
    if (rel.find("..") != std::string::npos) return httpd_resp_send_404(req);
    if (sendFsFile(req, rel)) return ESP_OK;
    if (rel == "index.html" || rel.find('.') == std::string::npos) return sendEmbeddedIndex(req);
    return httpd_resp_send_err(req, HTTPD_404_NOT_FOUND, nullptr);
}

esp_err_t on404(httpd_req_t* req, httpd_err_code_t) {
    if (wifiApActive()) {  // portail captif : tout ramène à l'interface
        httpd_resp_set_status(req, "302 Found");
        httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
        return httpd_resp_send(req, nullptr, 0);
    }
    httpd_resp_set_status(req, "404 Not Found");
    return httpd_resp_sendstr(req, "introuvable");
}

// ---------- websocket
esp_err_t hWs(httpd_req_t* req) {
    if (req->method == HTTP_GET) return ESP_OK;  // poignée de main
    httpd_ws_frame_t f = {};
    f.type = HTTPD_WS_TYPE_TEXT;
    if (httpd_ws_recv_frame(req, &f, 0) != ESP_OK) return ESP_FAIL;
    if (f.len == 0 || f.len > 256) return ESP_OK;
    char buf[257] = {};
    f.payload = (uint8_t*)buf;
    if (httpd_ws_recv_frame(req, &f, f.len) != ESP_OK) return ESP_FAIL;
    JsonDocument d;
    if (!deserializeJson(d, buf) && d["preview"].is<bool>()) {
        std::lock_guard<std::mutex> lk(wsMu);
        const int fd = httpd_req_to_sockfd(req);
        if (d["preview"].as<bool>()) previewFds.insert(fd);
        else previewFds.erase(fd);
    }
    return ESP_OK;
}

struct WsJob {
    int fd;
    bool binary;
    std::string payload;
};

void wsSend(void* arg) {
    WsJob* job = (WsJob*)arg;
    httpd_ws_frame_t f = {};
    f.type = job->binary ? HTTPD_WS_TYPE_BINARY : HTTPD_WS_TYPE_TEXT;
    f.payload = (uint8_t*)job->payload.data();
    f.len = job->payload.size();
    f.final = true;
    if (httpd_ws_send_frame_async(server, job->fd, &f) != ESP_OK) {
        std::lock_guard<std::mutex> lk(wsMu);
        previewFds.erase(job->fd);
    }
    delete job;
    inflight--;
}

void queueWs(int fd, bool binary, std::string payload) {
    if (inflight > 12) return;  // client lent : on saute cette frame
    WsJob* job = new WsJob{fd, binary, std::move(payload)};
    inflight++;
    if (httpd_queue_work(server, wsSend, job) != ESP_OK) { delete job; inflight--; }
}

std::string statusJson() {
    const RenderSnapshot snap = renderSnapshot();
    const AudioState a = deps.sensors.audio ? deps.sensors.audio() : AudioState();
    const ImuState im = deps.sensors.imu ? deps.sensors.imu() : ImuState();
    JsonDocument d;
    d["anim"] = snap.anim;
    d["fps"] = (int)(snap.fps + 0.5f);
    d["mA"] = snap.mA;
    d["level"] = a.level;
    JsonArray bands = d["bands"].to<JsonArray>();
    for (float b : a.bands) bands.add(roundf(b * 100) / 100);
    d["beat"] = a.beat;
    d["mic"] = a.present;
    JsonArray g = d["g"].to<JsonArray>();
    g.add(roundf(im.gx * 100) / 100); g.add(roundf(im.gy * 100) / 100); g.add(roundf(im.gz * 100) / 100);
    d["shake"] = im.shakeCount;
    d["temp"] = roundf(im.tempC * 10) / 10;
    d["imu"] = im.present;
    d["error"] = snap.lastError;
    d["playlist"] = snap.playlist;
    std::string s;
    serializeJson(d, s);
    return s;
}

esp_err_t hStatus(httpd_req_t* req) { return sendJson(req, statusJson()); }

esp_err_t hPreview(httpd_req_t* req) {
    static uint8_t preview[NVOX * 3];
    renderCopyPreview(preview);
    httpd_resp_set_type(req, "application/octet-stream");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, (const char*)preview, sizeof preview);
}

void wsBroadcastTask(void*) {
    static uint8_t preview[NVOX * 3];
    for (uint32_t tick = 0;; tick++) {
        vTaskDelay(pdMS_TO_TICKS(66));  // ~15 fps
        size_t n = 8;
        int fds[8];
        if (httpd_get_client_list(server, &n, fds) != ESP_OK) continue;
        std::set<int> pv;
        {
            std::lock_guard<std::mutex> lk(wsMu);
            pv = previewFds;
        }
        const bool sendStatus = tick % 3 == 0;
        std::string status;
        bool havePreview = false;
        for (size_t i = 0; i < n; i++) {
            if (httpd_ws_get_fd_info(server, fds[i]) != HTTPD_WS_CLIENT_WEBSOCKET) continue;
            if (sendStatus) {
                if (status.empty()) status = statusJson();
                queueWs(fds[i], false, status);
            }
            if (pv.count(fds[i])) {
                if (!havePreview) { renderCopyPreview(preview); havePreview = true; }
                queueWs(fds[i], true, std::string((const char*)preview, sizeof preview));
            }
        }
    }
}

void onClose(httpd_handle_t, int fd) {
    {
        std::lock_guard<std::mutex> lk(wsMu);
        previewFds.erase(fd);
    }
    close(fd);
}

void reg(const char* uri, httpd_method_t m, esp_err_t (*h)(httpd_req_t*), bool ws = false) {
    httpd_uri_t u = {};
    u.uri = uri;
    u.method = m;
    u.handler = h;
    u.is_websocket = ws;
    if (httpd_register_uri_handler(server, &u) != ESP_OK) ESP_LOGE(TAG, "route %s refusée", uri);
}
}  // namespace

bool webValidFileName(const std::string& name) { return validFileName(name); }

bool webStart(const WebDeps& d) {
    deps = d;
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.uri_match_fn = httpd_uri_match_wildcard;
    cfg.max_uri_handlers = 24;
    cfg.stack_size = 12288;  // vérification des scripts Lua dans la tâche HTTP
    cfg.max_open_sockets = 7;
    cfg.lru_purge_enable = true;
    cfg.close_fn = onClose;
    cfg.core_id = 0;
    if (httpd_start(&server, &cfg) != ESP_OK) { ESP_LOGE(TAG, "démarrage du serveur impossible"); return false; }
    reg("/api/info", HTTP_GET, hInfo);
    reg("/api/state", HTTP_GET, hState);
    reg("/api/config", HTTP_GET, hConfigGet);
    reg("/api/config", HTTP_POST, hConfigPost);
    reg("/api/animations", HTTP_GET, hAnimations);
    reg("/api/animation", HTTP_POST, hAnimationPost);
    reg("/api/params", HTTP_POST, hParamsPost);
    reg("/api/files/*", HTTP_GET, hFilesGet);
    reg("/api/files/*", HTTP_PUT, hFilesPut);
    reg("/api/files/*", HTTP_DELETE, hFilesDelete);
    reg("/api/lua/run", HTTP_POST, hLuaRun);
    reg("/api/test", HTTP_POST, hTest);
    reg("/api/wifi", HTTP_GET, hWifiGet);
    reg("/api/wifi", HTTP_POST, hWifiPost);
    reg("/api/ota", HTTP_POST, otaHandleUpload);
    reg("/api/reboot", HTTP_POST, hReboot);
    reg("/api/status", HTTP_GET, hStatus);
    reg("/api/preview", HTTP_GET, hPreview);
    reg("/ws", HTTP_GET, hWs, true);
    reg("/*", HTTP_GET, hStatic);
    httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, on404);
    xTaskCreatePinnedToCore(wsBroadcastTask, "wsbcast", 4096, nullptr, 4, nullptr, 0);
    ESP_LOGI(TAG, "serveur web prêt");
    return true;
}
