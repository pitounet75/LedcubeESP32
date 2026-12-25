#include "app_config.h"
#include <mutex>
#include "esp_log.h"
#include "audio_task.h"
#include "imu_mpu6050.h"
#include "render_task.h"
#include "storage.h"

static const char* TAG = "config";
static const char* kPath = "/fs/config.json";
static std::mutex mu;
static CubeConfig current = defaultConfig();

void appConfigLoad() {
    std::string json, err;
    CubeConfig c = defaultConfig();
    if (readFile(kPath, json)) {
        if (!configFromJson(json, c, err)) ESP_LOGW(TAG, "config.json ignorée : %s", err.c_str());
        else migrateLegacyConfig(json, c);
    } else {
        ESP_LOGI(TAG, "pas de config.json, valeurs par défaut");
    }
    std::lock_guard<std::mutex> lk(mu);
    current = c;
}

CubeConfig appConfigGet() {
    std::lock_guard<std::mutex> lk(mu);
    return current;
}

bool appConfigUpdate(const std::string& json, std::string& err) {
    CubeConfig c;
    {
        std::lock_guard<std::mutex> lk(mu);
        c = current;
        if (!configFromJson(json, c, err)) return false;
        if (!writeFileAtomic(kPath, configToJson(c))) { err = "écriture de config.json impossible"; return false; }
        current = c;
    }
    renderApplyConfig(c);
    audioConfigure(c.audio);
    imuConfigure(c.imu);
    return true;
}
