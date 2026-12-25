#include "config.h"
#include <ArduinoJson.h>

CubeConfig defaultConfig() {
    CubeConfig c;
    c.mapping = defaultMapping();
    return c;
}

static const char* const kShakeNames[] = {"none", "next", "random", "burst"};
const char* shakeActionName(ShakeAction a) { return kShakeNames[(int)a & 3]; }
bool shakeActionFromName(const char* s, ShakeAction& a) {
    for (int i = 0; i < 4; i++)
        if (strcmp(s, kShakeNames[i]) == 0) { a = (ShakeAction)i; return true; }
    return false;
}

template <typename T>
static T clampv(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }

template <typename T>
static void getNum(JsonVariantConst o, const char* key, T& dst, T lo, T hi) {
    JsonVariantConst v = o[key];
    if (v.is<double>() || v.is<long>()) dst = clampv<T>((T)v.as<double>(), lo, hi);
}
static void getBool(JsonVariantConst o, const char* key, bool& dst) {
    JsonVariantConst v = o[key];
    if (v.is<bool>()) dst = v.as<bool>();
}
static void getStr(JsonVariantConst o, const char* key, std::string& dst) {
    JsonVariantConst v = o[key];
    if (v.is<const char*>()) dst = v.as<const char*>();
}

bool configFromJson(const std::string& json, CubeConfig& inout, std::string& err) {
    JsonDocument doc;
    DeserializationError de = deserializeJson(doc, json);
    if (de) { err = std::string("JSON invalide : ") + de.c_str(); return false; }
    if (!doc.is<JsonObjectConst>()) { err = "JSON : objet attendu"; return false; }
    CubeConfig c = inout;

    if (JsonVariantConst m = doc["mapping"]; m.is<JsonObjectConst>()) {
        if (JsonArrayConst boards = m["boards"]; boards) {
            if (boards.size() != 4) { err = "mapping.boards : 4 cartes attendues"; return false; }
            for (int i = 0; i < 4; i++) {
                JsonVariantConst b = boards[i];
                BoardCfg& bc = c.mapping.boards[i];
                if (b["quad"].is<const char*>() && !quadrantFromName(b["quad"].as<const char*>(), bc.quadrant)) {
                    err = "mapping : quadrant inconnu"; return false;
                }
                if (b["rot"].is<int>()) bc.rotation = (uint16_t)b["rot"].as<int>();
                if (b["outA"].is<int>()) bc.outA = (uint8_t)clampv(b["outA"].as<int>(), 0, 255);
                if (b["outB"].is<int>()) bc.outB = (uint8_t)clampv(b["outB"].as<int>(), 0, 255);
                getBool(b, "mirror", bc.mirror);
                getBool(b, "chain", bc.chain);
            }
        }
        getBool(m, "strandStartsBottom", c.mapping.strandStartsBottom);
        getBool(m, "flipX", c.mapping.flipX);
        getBool(m, "flipY", c.mapping.flipY);
        getBool(m, "flipZ", c.mapping.flipZ);
        if (m["rotateZ"].is<int>()) c.mapping.rotateZ = (uint16_t)m["rotateZ"].as<int>();
    }
    if (JsonVariantConst p = doc["pins"]; p.is<JsonObjectConst>()) {
        if (JsonArrayConst led = p["led"]; led) {
            if (led.size() != NLANES) { err = "pins.led : 8 broches attendues"; return false; }
            for (int i = 0; i < NLANES; i++) c.pins.led[i] = clampv(led[i].as<int>(), 0, 39);
        }
        getNum(p, "wr", c.pins.wr, 0, 39);       getNum(p, "dc", c.pins.dc, 0, 39);
        getNum(p, "micSck", c.pins.micSck, 0, 39); getNum(p, "micWs", c.pins.micWs, 0, 39);
        getNum(p, "micSd", c.pins.micSd, 0, 39); getNum(p, "sda", c.pins.sda, 0, 39);
        getNum(p, "scl", c.pins.scl, 0, 39);
    }
    if (JsonVariantConst l = doc["led"]; l.is<JsonObjectConst>()) {
        getNum<uint8_t>(l, "brightness", c.led.brightness, 0, 255);
        if (l["maxCurrentA"].is<double>() || l["maxCurrentA"].is<long>())
            c.led.maxmA = (uint32_t)(clampv(l["maxCurrentA"].as<double>(), 1.0, 60.0) * 1000.0);
        getNum<uint16_t>(l, "fps", c.fps, 10, 120);
        getNum(l, "gamma", c.led.gamma, 1.0f, 3.0f);
        getBool(l, "swapPairs", c.swapPairs);
        if (l["colorOrder"].is<const char*>() && !colorOrderFromName(l["colorOrder"].as<const char*>(), c.led.order)) {
            err = "led.colorOrder inconnu"; return false;
        }
    }
    if (JsonVariantConst a = doc["audio"]; a.is<JsonObjectConst>()) {
        getNum(a, "gain", c.audio.gain, 0.1f, 20.0f);
        getBool(a, "agc", c.audio.agc);
        getNum(a, "beatSensitivity", c.audio.beatSensitivity, 1.0f, 3.0f);
        getNum(a, "smoothing", c.audio.smoothing, 0.0f, 0.95f);
    }
    if (JsonVariantConst im = doc["imu"]; im.is<JsonObjectConst>()) {
        getStr(im, "axisMap", c.imu.axisMap);
        getNum(im, "shakeThreshold", c.imu.shakeThreshold, 0.5f, 4.0f);
        if (im["shakeAction"].is<const char*>() && !shakeActionFromName(im["shakeAction"].as<const char*>(), c.imu.shakeAction)) {
            err = "imu.shakeAction inconnu"; return false;
        }
    }
    getStr(doc.as<JsonVariantConst>(), "startup", c.startup);
    getStr(doc.as<JsonVariantConst>(), "hostname", c.hostname);
    if (JsonVariantConst pl = doc["playlist"]; pl.is<JsonObjectConst>()) {
        getBool(pl, "enabled", c.playlist.enabled);
        getBool(pl, "shuffle", c.playlist.shuffle);
        if (JsonArrayConst items = pl["items"]; items) {
            c.playlist.items.clear();
            for (JsonVariantConst it : items) {
                PlaylistItem pi;
                pi.id = it["id"] | "";
                if (pi.id.empty()) { err = "playlist : id manquant"; return false; }
                pi.seconds = clampv<uint32_t>(it["seconds"] | 30u, 1u, 86400u);
                for (JsonPairConst kv : it["params"].as<JsonObjectConst>()) pi.params[kv.key().c_str()] = kv.value().as<double>();
                c.playlist.items.push_back(pi);
            }
        }
    }

    static VoxelAddr scratch[NVOX];
    std::string merr;
    if (!buildMap(c.mapping, scratch, merr)) { err = "mapping : " + merr; return false; }
    inout = c;
    return true;
}

std::string configToJson(const CubeConfig& c) {
    JsonDocument doc;
    JsonObject m = doc["mapping"].to<JsonObject>();
    JsonArray boards = m["boards"].to<JsonArray>();
    for (const BoardCfg& b : c.mapping.boards) {
        JsonObject o = boards.add<JsonObject>();
        o["quad"] = quadrantName(b.quadrant);
        o["rot"] = b.rotation;
        o["outA"] = b.outA;
        o["outB"] = b.outB;
        o["mirror"] = b.mirror;
        o["chain"] = b.chain;
    }
    m["strandStartsBottom"] = c.mapping.strandStartsBottom;
    m["flipX"] = c.mapping.flipX; m["flipY"] = c.mapping.flipY; m["flipZ"] = c.mapping.flipZ;
    m["rotateZ"] = c.mapping.rotateZ;

    JsonObject p = doc["pins"].to<JsonObject>();
    JsonArray led = p["led"].to<JsonArray>();
    for (int pin : c.pins.led) led.add(pin);
    p["wr"] = c.pins.wr; p["dc"] = c.pins.dc;
    p["micSck"] = c.pins.micSck; p["micWs"] = c.pins.micWs; p["micSd"] = c.pins.micSd;
    p["sda"] = c.pins.sda; p["scl"] = c.pins.scl;

    JsonObject l = doc["led"].to<JsonObject>();
    l["brightness"] = c.led.brightness;
    l["maxCurrentA"] = c.led.maxmA / 1000.0;
    l["fps"] = c.fps;
    l["gamma"] = c.led.gamma;
    l["colorOrder"] = colorOrderName(c.led.order);
    l["swapPairs"] = c.swapPairs;

    JsonObject a = doc["audio"].to<JsonObject>();
    a["gain"] = c.audio.gain; a["agc"] = c.audio.agc;
    a["beatSensitivity"] = c.audio.beatSensitivity; a["smoothing"] = c.audio.smoothing;

    JsonObject im = doc["imu"].to<JsonObject>();
    im["axisMap"] = c.imu.axisMap;
    im["shakeThreshold"] = c.imu.shakeThreshold;
    im["shakeAction"] = shakeActionName(c.imu.shakeAction);

    doc["startup"] = c.startup;
    doc["hostname"] = c.hostname;
    JsonObject pl = doc["playlist"].to<JsonObject>();
    pl["enabled"] = c.playlist.enabled;
    pl["shuffle"] = c.playlist.shuffle;
    JsonArray items = pl["items"].to<JsonArray>();
    for (const PlaylistItem& it : c.playlist.items) {
        JsonObject o = items.add<JsonObject>();
        o["id"] = it.id;
        o["seconds"] = it.seconds;
        JsonObject prm = o["params"].to<JsonObject>();
        for (const auto& kv : it.params) prm[kv.first] = kv.second;
    }
    std::string out;
    serializeJson(doc, out);
    return out;
}

void migrateLegacyConfig(const std::string& json, CubeConfig& c) {
    if (json.find("\"boards\"") == std::string::npos || json.find("\"chain\"") != std::string::npos) return;
    const MappingCfg old = splitMapping();
    bool isOldDefault = true;
    for (int b = 0; b < 4; b++) {
        const BoardCfg& x = c.mapping.boards[b];
        const BoardCfg& o = old.boards[b];
        isOldDefault &= x.quadrant == o.quadrant && x.rotation == o.rotation && x.outA == o.outA &&
                        x.outB == o.outB && x.mirror == o.mirror;
    }
    const MappingCfg def = defaultMapping();
    for (int b = 0; b < 4; b++) {
        if (isOldDefault) c.mapping.boards[b] = def.boards[b];
        else c.mapping.boards[b].chain = false;
    }
}
