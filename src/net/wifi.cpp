#include "net/wifi.h"
#include <string.h>
#include <algorithm>
#include <atomic>
#include "driver/gpio.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "mdns.h"
#include "nvs.h"

static const char* TAG = "wifi";
static std::atomic<bool> connected{false};
static std::atomic<bool> apActive{false};
static std::string staSsid;
static std::string apSsid;
static char ipStr[16] = "0.0.0.0";
static esp_netif_t* apNetif = nullptr;

static bool loadCreds(std::string& ssid, std::string& pass) {
    nvs_handle_t h;
    if (nvs_open("wifi", NVS_READONLY, &h) != ESP_OK) return false;
    char s[33] = {}, p[65] = {};
    size_t ls = sizeof s, lp = sizeof p;
    bool ok = nvs_get_str(h, "ssid", s, &ls) == ESP_OK && s[0];
    if (ok && nvs_get_str(h, "pass", p, &lp) != ESP_OK) p[0] = 0;
    nvs_close(h);
    ssid = s; pass = p;
    return ok;
}

bool wifiSaveCredentials(const std::string& ssid, const std::string& pass) {
    if (ssid.empty() || ssid.size() > 32 || pass.size() > 64) return false;
    nvs_handle_t h;
    if (nvs_open("wifi", NVS_READWRITE, &h) != ESP_OK) return false;
    bool ok = nvs_set_str(h, "ssid", ssid.c_str()) == ESP_OK && nvs_set_str(h, "pass", pass.c_str()) == ESP_OK &&
              nvs_commit(h) == ESP_OK;
    nvs_close(h);
    return ok;
}

bool wifiConnected() { return connected; }
bool wifiApActive() { return apActive; }

std::string wifiStatusJson() {
    char buf[200];
    wifi_ap_record_t ap = {};
    int rssi = (connected && esp_wifi_sta_get_ap_info(&ap) == ESP_OK) ? ap.rssi : 0;
    snprintf(buf, sizeof buf, "{\"connected\":%s,\"ssid\":\"%s\",\"ip\":\"%s\",\"rssi\":%d,\"ap\":%s,\"apSsid\":\"%s\"}",
             connected ? "true" : "false", staSsid.c_str(), ipStr, rssi, apActive ? "true" : "false", apSsid.c_str());
    return buf;
}

// --- DNS captif : répond 192.168.4.1 à toute requête quand le point d'accès est actif.
static void dnsTask(void*) {
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(53);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(sock, (sockaddr*)&addr, sizeof addr) != 0) { ESP_LOGE(TAG, "DNS : bind"); vTaskDelete(nullptr); }
    uint8_t buf[512];
    while (true) {
        sockaddr_in from;
        socklen_t fl = sizeof from;
        int n = recvfrom(sock, buf, sizeof(buf) - 16, 0, (sockaddr*)&from, &fl);
        if (n < 12 || !apActive) continue;
        if ((buf[2] & 0x80) || buf[5] != 1) continue;  // pas une requête, ou plusieurs questions
        int q = 12;
        while (q < n && buf[q]) q += buf[q] + 1;
        q += 5;  // octet nul + type + classe
        if (q > n) continue;
        buf[2] = 0x81; buf[3] = 0x80;                  // réponse, récursion disponible
        buf[6] = 0; buf[7] = 1; buf[8] = buf[9] = buf[10] = buf[11] = 0;
        const uint8_t ans[16] = {0xC0, 0x0C, 0, 1, 0, 1, 0, 0, 0, 60, 0, 4, 192, 168, 4, 1};
        memcpy(buf + q, ans, sizeof ans);
        sendto(sock, buf, q + sizeof ans, 0, (sockaddr*)&from, fl);
    }
}

static void startAp() {
    if (apActive) return;
    uint8_t mac[6];
    esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
    char name[32];
    snprintf(name, sizeof name, "LedCube-%02X%02X", mac[4], mac[5]);
    apSsid = name;
    wifi_config_t ap = {};
    memcpy(ap.ap.ssid, name, strlen(name));
    ap.ap.ssid_len = strlen(name);
    ap.ap.channel = 1;
    ap.ap.max_connection = 4;
    ap.ap.authmode = WIFI_AUTH_OPEN;
    // Une balise toutes les 300 TU (307 ms) au lieu de 100 : chaque balise perturbe le micro INMP441.
    ap.ap.beacon_interval = 300;
    esp_wifi_set_mode(WIFI_MODE_APSTA);
    esp_wifi_set_config(WIFI_IF_AP, &ap);
    apActive = true;
    ESP_LOGI(TAG, "point d'accès %s (http://192.168.4.1)", name);
}

static void onEvent(void*, esp_event_base_t base, int32_t id, void* data) {
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (!staSsid.empty()) esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        connected = false;
        if (!staSsid.empty()) esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        auto* e = (ip_event_got_ip_t*)data;
        snprintf(ipStr, sizeof ipStr, IPSTR, IP2STR(&e->ip_info.ip));
        connected = true;
        ESP_LOGI(TAG, "connecté à %s, IP %s", staSsid.c_str(), ipStr);
    }
}

static void supervisorTask(void* arg) {
    const int* pins = (const int*)arg;
    const int led = pins[0], button = pins[1];
    if (led >= 0) { gpio_reset_pin((gpio_num_t)led); gpio_set_direction((gpio_num_t)led, GPIO_MODE_OUTPUT); }
    if (button >= 0) {
        gpio_reset_pin((gpio_num_t)button);
        gpio_set_direction((gpio_num_t)button, GPIO_MODE_INPUT);
        gpio_set_pull_mode((gpio_num_t)button, GPIO_PULLUP_ONLY);
    }
    int pressedMs = 0, sinceStartMs = 0, tick = 0;
    while (true) {
        vTaskDelay(pdMS_TO_TICKS(50));
        sinceStartMs += 50;
        tick++;
        if (!connected && !apActive && sinceStartMs > 15000) startAp();
        if (button >= 0) {
            pressedMs = gpio_get_level((gpio_num_t)button) == 0 ? pressedMs + 50 : 0;
            if (pressedMs >= 5000 && !apActive) startAp();
        }
        if (led >= 0) {
            const int level = connected ? 1 : (apActive ? ((tick / 10) & 1) : ((tick / 2) & 1));
            gpio_set_level((gpio_num_t)led, level);
        }
    }
}

void wifiStart(const std::string& hostname, int statusLedPin, int bootButtonPin) {
    static int pins[2];
    pins[0] = statusLedPin; pins[1] = bootButtonPin;
    esp_netif_init();
    esp_event_loop_create_default();
    esp_netif_create_default_wifi_sta();
    apNetif = esp_netif_create_default_wifi_ap();
    wifi_init_config_t ic = WIFI_INIT_CONFIG_DEFAULT();
    esp_wifi_init(&ic);
    esp_wifi_set_storage(WIFI_STORAGE_RAM);
    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, onEvent, nullptr);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, onEvent, nullptr);
    esp_wifi_set_ps(WIFI_PS_NONE);

    std::string pass;
    if (loadCreds(staSsid, pass)) {
        wifi_config_t sta = {};
        memcpy(sta.sta.ssid, staSsid.data(), std::min(staSsid.size(), sizeof sta.sta.ssid));
        memcpy(sta.sta.password, pass.data(), std::min(pass.size(), sizeof sta.sta.password));
        esp_wifi_set_mode(WIFI_MODE_STA);
        esp_wifi_set_config(WIFI_IF_STA, &sta);
        ESP_LOGI(TAG, "connexion à %s…", staSsid.c_str());
    } else {
        staSsid.clear();
        esp_wifi_set_mode(WIFI_MODE_STA);
        startAp();
    }
    esp_wifi_start();

    if (mdns_init() == ESP_OK) {
        mdns_hostname_set(hostname.c_str());
        mdns_instance_name_set("Cube LED 10x10x10");
        mdns_service_add(nullptr, "_http", "_tcp", 80, nullptr, 0);
    }
    xTaskCreatePinnedToCore(dnsTask, "dns", 3072, nullptr, 3, nullptr, 0);
    xTaskCreatePinnedToCore(supervisorTask, "wifisup", 3072, pins, 3, nullptr, 0);
}
