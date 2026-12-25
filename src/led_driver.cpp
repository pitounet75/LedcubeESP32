#include "led_driver.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"

static const char* TAG = "led";

// Horloge de tranche : 80 MHz / 2 / 17 = 2,353 MHz → 425 ns par tranche
// (T0H 425 ns, T1H 850 ns, bit 1,275 µs, reset 720 tranches = 306 µs).
// Le pilote arrondit le diviseur vers le bas : on demande 2,3 MHz pour obtenir 17.
static constexpr uint32_t kRequestedPclk = 2300000;

bool LedDriver::onDone(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t*, void* ctx) {
    LedDriver* self = static_cast<LedDriver*>(ctx);
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(self->done_, &woken);
    return woken == pdTRUE;
}

bool LedDriver::begin(const int dataPins[NLANES], int wrPin, int dcPin, bool swapPairs) {
    swap_ = swapPairs;
    done_ = xSemaphoreCreateBinary();
    buf_ = (uint8_t*)heap_caps_malloc(WS_BUF_BYTES, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!done_ || !buf_) { ESP_LOGE(TAG, "mémoire insuffisante"); return false; }

    esp_lcd_i80_bus_config_t bc = {};
    bc.dc_gpio_num = (gpio_num_t)dcPin;
    bc.wr_gpio_num = (gpio_num_t)wrPin;
    bc.clk_src = LCD_CLK_SRC_DEFAULT;
    for (int i = 0; i < NLANES; i++) bc.data_gpio_nums[i] = (gpio_num_t)dataPins[i];
    bc.bus_width = 8;
    bc.max_transfer_bytes = WS_BUF_BYTES;
    bc.dma_burst_size = 32;
    esp_err_t e = esp_lcd_new_i80_bus(&bc, &bus_);
    if (e != ESP_OK) { ESP_LOGE(TAG, "bus i80 : %s", esp_err_to_name(e)); return false; }

    esp_lcd_panel_io_i80_config_t ic = {};
    ic.cs_gpio_num = GPIO_NUM_NC;
    ic.pclk_hz = kRequestedPclk;
    ic.trans_queue_depth = 2;
    ic.on_color_trans_done = &LedDriver::onDone;
    ic.user_ctx = this;
    ic.lcd_cmd_bits = 8;   // la phase commande émet l'octet 0x00 : toutes les lignes restent basses
    ic.lcd_param_bits = 8;
    ic.dc_levels.dc_idle_level = 0;
    ic.dc_levels.dc_cmd_level = 0;
    ic.dc_levels.dc_dummy_level = 0;
    ic.dc_levels.dc_data_level = 1;
    e = esp_lcd_new_panel_io_i80(bus_, &ic, &io_);
    if (e != ESP_OK) { ESP_LOGE(TAG, "io i80 : %s", esp_err_to_name(e)); io_ = nullptr; return false; }
    ESP_LOGI(TAG, "8 sorties prêtes (DMA I2S0)");
    return true;
}

void LedDriver::waitDone() {
    if (busy_) {
        if (xSemaphoreTake(done_, pdMS_TO_TICKS(50)) != pdTRUE) t_.timeouts++;
        busy_ = false;
    }
}

bool LedDriver::show(const Lanes& lanes) {
    if (!io_) return false;
    // L'encodage se fait pendant que le DMA envoie encore la frame précédente
    // (le pilote recopie nos octets dans son propre tampon DMA).
    const int64_t t0 = esp_timer_get_time();
    const size_t n = wsEncodeParallel(lanes, buf_, WS_BUF_BYTES, swap_);
    if (n == 0) return false;
    const int64_t t1 = esp_timer_get_time();
    waitDone();
    const int64_t t2 = esp_timer_get_time();
    // Commande 0 (et non -1) : -1 émettrait 0xFF, une impulsion parasite sur les 8 lignes.
    esp_err_t e = esp_lcd_panel_io_tx_color(io_, 0, buf_, n);
    if (e != ESP_OK) { ESP_LOGW(TAG, "tx : %s", esp_err_to_name(e)); return false; }
    busy_ = true;
    const int64_t t3 = esp_timer_get_time();
    t_.frames++;
    t_.encodeUs += t1 - t0;
    t_.waitUs += t2 - t1;
    t_.txUs += t3 - t2;
    return true;
}

LedDriver::Timing LedDriver::takeTiming() {
    Timing t = t_;
    t_ = {};
    return t;
}
