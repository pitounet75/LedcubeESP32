#include <stdio.h>
#include "esp_log.h"
#include "esp_system.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "cube_types.h"

static const char* TAG = "main";

extern "C" void app_main(void) {
    uint32_t flashSize = 0;
    esp_flash_get_size(nullptr, &flashSize);
    ESP_LOGI(TAG, "ledcube boot, flash %lu octets, tas libre %u", (unsigned long)flashSize,
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT));
}
