// Pilote 8 sorties WS2812 en parallèle via le périphérique I2S0 en mode LCD i80 (DMA).
#pragma once
#include "ws_encoder.h"
#include "esp_lcd_io_i80.h"
#include "esp_lcd_panel_io.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

class LedDriver {
public:
    // wrPin et dcPin : sorties internes du bus i80, à laisser non câblées.
    bool begin(const int dataPins[NLANES], int wrPin, int dcPin, bool swapPairs);
    // Encode puis lance le DMA ; attend d'abord la fin de l'envoi précédent.
    bool show(const Lanes& lanes);
    void waitDone();
    bool ok() const { return io_ != nullptr; }
    // Diagnostic : temps cumulés (µs) depuis le dernier appel, puis remis à zéro.
    struct Timing { uint32_t frames, encodeUs, waitUs, txUs, timeouts; };
    Timing takeTiming();

private:
    static bool IRAM_ATTR onDone(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t*, void* ctx);
    esp_lcd_i80_bus_handle_t bus_ = nullptr;
    esp_lcd_panel_io_handle_t io_ = nullptr;
    SemaphoreHandle_t done_ = nullptr;
    uint8_t* buf_ = nullptr;
    bool swap_ = false;
    bool busy_ = false;
    Timing t_{};
};
