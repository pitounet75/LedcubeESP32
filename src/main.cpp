#include "esp_log.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "anims/builtin.h"
#include "app_config.h"
#include "led_driver.h"
#include "render_task.h"
#include "storage.h"

static const char* TAG = "main";
static LedDriver led;

extern "C" void app_main(void) {
    uint32_t flashSize = 0;
    esp_flash_get_size(nullptr, &flashSize);
    ESP_LOGI(TAG, "ledcube boot, flash %lu octets, tas libre %u", (unsigned long)flashSize,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT));

    storageMount();
    appConfigLoad();
    const CubeConfig cfg = appConfigGet();
    if (!led.begin(cfg.pins.led, cfg.pins.wr, cfg.pins.dc, cfg.swapPairs)) ESP_LOGE(TAG, "pilote LED indisponible");

    SensorSources sensors;
    renderStart(cfg, &led, sensors, [](AnimManager& m) {
        static VoxelAddr testMap[NVOX];
        std::string e;
        buildMap(appConfigGet().mapping, testMap, e);
        registerBuiltins(m, testMap);
    });
    ESP_LOGI(TAG, "démarré, tas libre %u", (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT));
}
