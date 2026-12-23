#include <stdio.h>
#include "esp_log.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mapping.h"
#include "pipeline.h"
#include "led_driver.h"

static const char* TAG = "main";

// Point de contrôle 1 (temporaire) : chaque sortie dans sa couleur.
static const Rgb kLaneColors[NLANES] = {{255, 0, 0}, {0, 255, 0}, {0, 0, 255}, {255, 255, 0},
                                        {0, 255, 255}, {255, 0, 255}, {255, 255, 255}, {255, 128, 0}};

extern "C" void app_main(void) {
    uint32_t flashSize = 0;
    esp_flash_get_size(nullptr, &flashSize);
    ESP_LOGI(TAG, "ledcube boot, flash %lu octets, tas libre %u", (unsigned long)flashSize,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT));

    static VoxelAddr map[NVOX];
    std::string err;
    buildMap(defaultMapping(), map, err);
    static LedDriver led;
    const int pins[NLANES] = {16, 17, 18, 19, 23, 25, 26, 27};
    if (!led.begin(pins, 4, 13, false)) return;

    static Frame f;
    static Lanes lanes;
    PipelineCfg pc; pc.brightness = 16;
    PipelineStats st;
    for (int i = 0; i < NVOX; i++) f.px[i] = kLaneColors[map[i].out];
    while (true) {
        pipelineProcess(f, pc, map, lanes, st);
        led.show(lanes);
        vTaskDelay(pdMS_TO_TICKS(33));
    }
}
