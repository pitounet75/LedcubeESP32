#include "sysinfo.h"
#include "esp_system.h"
#include "nvs.h"

static uint32_t boots = 0;

uint32_t sysBootCountIncrement() {
    nvs_handle_t h;
    if (nvs_open("sys", NVS_READWRITE, &h) != ESP_OK) return 0;
    nvs_get_u32(h, "boots", &boots);
    boots++;
    nvs_set_u32(h, "boots", boots);
    nvs_commit(h);
    nvs_close(h);
    return boots;
}

uint32_t sysBootCount() { return boots; }

const char* sysResetReason() {
    switch (esp_reset_reason()) {
        case ESP_RST_POWERON: return "alimentation";
        case ESP_RST_SW: return "logiciel";
        case ESP_RST_PANIC: return "plantage";
        case ESP_RST_INT_WDT:
        case ESP_RST_TASK_WDT:
        case ESP_RST_WDT: return "watchdog";
        case ESP_RST_BROWNOUT: return "baisse de tension";
        case ESP_RST_EXT: return "bouton reset";
        default: return "autre";
    }
}
