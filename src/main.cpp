#include "esp_log.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "nvs_flash.h"
#include "anims/builtin.h"
#include "app_config.h"
#include "audio_task.h"
#include "imu_mpu6050.h"
#include "frame_files.h"
#include "led_driver.h"
#include "lua_scripts.h"
#include "net/ota.h"
#include "net/web.h"
#include "net/wifi.h"
#include "render_task.h"
#include "storage.h"
#include "sysinfo.h"

static const char* TAG = "main";
static LedDriver led;
static constexpr int kStatusLed = 2;
static constexpr int kBootButton = 0;

extern "C" void app_main(void) {
    esp_err_t e = nvs_flash_init();
    if (e == ESP_ERR_NVS_NO_FREE_PAGES || e == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        nvs_flash_erase();
        nvs_flash_init();
    }
    const uint32_t boots = sysBootCountIncrement();
    uint32_t flashSize = 0;
    esp_flash_get_size(nullptr, &flashSize);
    ESP_LOGI(TAG, "ledcube boot n°%lu (%s), flash %lu octets, tas libre %u", (unsigned long)boots, sysResetReason(),
             (unsigned long)flashSize, (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT));

    storageMount();
    appConfigLoad();
    const CubeConfig cfg = appConfigGet();
    if (!led.begin(cfg.pins.led, cfg.pins.wr, cfg.pins.dc, cfg.swapPairs)) ESP_LOGE(TAG, "pilote LED indisponible");

    audioStart(cfg.pins, cfg.audio);
    SensorSources sensors;
    sensors.audio = audioGetState;
    imuStart(cfg.pins, cfg.imu);
    sensors.imu = imuGetState;
    sensors.takeShake = imuTakeShake;
    renderStart(cfg, &led, sensors, [](AnimManager& m) {
        static VoxelAddr testMap[NVOX];
        std::string err;
        buildMap(appConfigGet().mapping, testMap, err);
        registerBuiltins(m, testMap);
        luaRegisterAll(m);
        frameFilesRegisterAll(m);
    });

    wifiStart(cfg.hostname, kStatusLed, kBootButton);
    WebDeps deps;
    deps.sensors = sensors;
    deps.luaRun = luaTryRun;
    deps.filesChanged = [](const std::string& dir, const std::string& name, bool removed) {
        luaOnFilesChanged(dir, name, removed);
        frameFilesOnChanged(dir, name, removed);
    };
    webStart(deps);
    otaStartValidationWatch();
    ESP_LOGI(TAG, "démarré, tas libre %u", (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT));
}
