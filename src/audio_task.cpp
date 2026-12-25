#include "audio_task.h"
#include <mutex>
#include <stdio.h>
#include <stdlib.h>
#include "driver/uart.h"
#include "driver/i2s_std.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char* TAG = "audio";
static i2s_chan_handle_t rx = nullptr;
static std::mutex mu;
static AudioAnalyzer* analyzer = nullptr;
static AudioState shared;

// Enregistrement de diagnostic : « R » reçu sur l'USB → la liaison passe à 921 600 bauds et 5 s de PCM 16 bits
// sont envoyées en direct, en base64 (lignes « B64: ») entre « REC BEGIN » et « REC END », puis retour à 115 200.
static int recLeft = 0;

static void recPoll(const int16_t* pcm, int n) {
    uint8_t c;
    if (recLeft == 0) {
        if (uart_read_bytes(UART_NUM_0, &c, 1, 0) != 1 || c != 'R') return;
        uart_wait_tx_done(UART_NUM_0, pdMS_TO_TICKS(200));
        uart_set_baudrate(UART_NUM_0, 921600);
        vTaskDelay(pdMS_TO_TICKS(500));  // laisse le PC changer de vitesse
        printf("\nREC BEGIN %d\n", AUDIO_RATE);
        recLeft = AUDIO_RATE * 5;
        return;  // ce bloc est périmé (lu avant la pause) : on commence au suivant
    }
    static const char* k = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    static char out[4 + 256 * 2 / 3 * 4 + 8];
    const int m = n < recLeft ? n : recLeft;
    const uint8_t* in = (const uint8_t*)pcm;
    const int bytes = m * 2;
    int o = 0;
    out[o++] = 'B'; out[o++] = '6'; out[o++] = '4'; out[o++] = ':';
    for (int i = 0; i < bytes; i += 3) {
        const uint32_t v = in[i] << 16 | (i + 1 < bytes ? in[i + 1] << 8 : 0) | (i + 2 < bytes ? in[i + 2] : 0);
        out[o++] = k[v >> 18 & 63];
        out[o++] = k[v >> 12 & 63];
        out[o++] = i + 1 < bytes ? k[v >> 6 & 63] : '=';
        out[o++] = i + 2 < bytes ? k[v & 63] : '=';
    }
    out[o++] = '\n';
    fwrite(out, 1, o, stdout);
    recLeft -= m;
    if (recLeft == 0) {
        printf("REC END\n");
        fflush(stdout);
        uart_wait_tx_done(UART_NUM_0, pdMS_TO_TICKS(500));
        uart_set_baudrate(UART_NUM_0, 115200);
    }
}

static void audioTask(void*) {
    static int32_t raw[256 * 2];
    static int16_t pcm[256];
    while (true) {
        size_t got = 0;
        if (i2s_channel_read(rx, raw, sizeof raw, &got, 100) != ESP_OK || got == 0) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }
        const int frames = got / 8;
        // Le canal utile dépend du câblage L/R et d'une inversion connue de l'ESP32 : on garde le plus énergique.
        int64_t e0 = 0, e1 = 0;
        for (int i = 0; i < frames; i++) { e0 += llabs(raw[2 * i] >> 14); e1 += llabs(raw[2 * i + 1] >> 14); }
        const int ch = e1 > e0 ? 1 : 0;
        for (int i = 0; i < frames; i++) {
            int32_t v = raw[2 * i + ch] >> 14;
            pcm[i] = (int16_t)(v > 32767 ? 32767 : (v < -32768 ? -32768 : v));
        }
        recPoll(pcm, frames);
        std::lock_guard<std::mutex> lk(mu);
        analyzer->push(pcm, frames);
        shared = analyzer->state();
    }
}

bool audioStart(const PinCfg& pins, const AudioCfg& cfg) {
    analyzer = new AudioAnalyzer();
    uart_driver_install(UART_NUM_0, 256, 0, 0, nullptr, 0);  // lecture de la commande d'enregistrement
    analyzer->configure(cfg);
    i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    cc.dma_frame_num = 256;
    if (i2s_new_channel(&cc, nullptr, &rx) != ESP_OK) { ESP_LOGE(TAG, "pas de canal I2S libre"); return false; }
    i2s_std_config_t sc = {};
    sc.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(AUDIO_RATE);
    sc.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
    sc.gpio_cfg.mclk = I2S_GPIO_UNUSED;
    sc.gpio_cfg.bclk = (gpio_num_t)pins.micSck;
    sc.gpio_cfg.ws = (gpio_num_t)pins.micWs;
    sc.gpio_cfg.dout = I2S_GPIO_UNUSED;
    sc.gpio_cfg.din = (gpio_num_t)pins.micSd;
    if (i2s_channel_init_std_mode(rx, &sc) != ESP_OK || i2s_channel_enable(rx) != ESP_OK) {
        ESP_LOGE(TAG, "initialisation I2S impossible");
        return false;
    }
    ESP_LOGI(TAG, "micro INMP441 : SCK %d, WS %d, SD %d", pins.micSck, pins.micWs, pins.micSd);
    return xTaskCreatePinnedToCore(audioTask, "audio", 4096, nullptr, 6, nullptr, 0) == pdPASS;
}

AudioState audioGetState() {
    std::lock_guard<std::mutex> lk(mu);
    return shared;
}

void audioConfigure(const AudioCfg& cfg) {
    std::lock_guard<std::mutex> lk(mu);
    if (analyzer) analyzer->configure(cfg);
}
