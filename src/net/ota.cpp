#include "net/ota.h"
#include <string.h>
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "net/wifi.h"
#include "render_task.h"

static const char* TAG = "ota";

static esp_err_t reply(httpd_req_t* req, const char* status, const char* json) {
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, json);
}

static void restartTask(void*) {
    vTaskDelay(pdMS_TO_TICKS(1000));
    esp_restart();
}

esp_err_t otaHandleUpload(httpd_req_t* req) {
    const esp_partition_t* part = esp_ota_get_next_update_partition(nullptr);
    if (!part) return reply(req, "500 Internal Server Error", "{\"error\":\"pas de partition OTA\"}");
    if (req->content_len == 0 || req->content_len > part->size)
        return reply(req, "400 Bad Request", "{\"error\":\"taille de firmware invalide\"}");
    esp_ota_handle_t h = 0;
    if (esp_ota_begin(part, OTA_SIZE_UNKNOWN, &h) != ESP_OK)
        return reply(req, "500 Internal Server Error", "{\"error\":\"esp_ota_begin\"}");
    static char buf[4096];
    size_t left = req->content_len;
    bool first = true;
    while (left > 0) {
        int n = httpd_req_recv(req, buf, left < sizeof buf ? left : sizeof buf);
        if (n == HTTPD_SOCK_ERR_TIMEOUT) continue;
        if (n <= 0) { esp_ota_abort(h); return reply(req, "400 Bad Request", "{\"error\":\"réception interrompue\"}"); }
        if (first) {
            first = false;
            if ((uint8_t)buf[0] != 0xE9) {  // octet magique d'une image ESP32
                esp_ota_abort(h);
                return reply(req, "400 Bad Request", "{\"error\":\"ce n'est pas un firmware ESP32\"}");
            }
        }
        if (esp_ota_write(h, buf, n) != ESP_OK) { esp_ota_abort(h); return reply(req, "500 Internal Server Error", "{\"error\":\"écriture flash\"}"); }
        left -= n;
    }
    esp_err_t e = esp_ota_end(h);
    if (e != ESP_OK) {
        ESP_LOGW(TAG, "image refusée : %s", esp_err_to_name(e));
        return reply(req, "400 Bad Request", "{\"error\":\"image invalide\"}");
    }
    if (esp_ota_set_boot_partition(part) != ESP_OK)
        return reply(req, "500 Internal Server Error", "{\"error\":\"partition de boot\"}");
    ESP_LOGI(TAG, "nouveau firmware écrit dans %s, redémarrage", part->label);
    reply(req, "200 OK", "{\"ok\":true,\"reboot\":true}");
    xTaskCreate(restartTask, "restart", 2048, nullptr, 5, nullptr);
    return ESP_OK;
}

static void validationTask(void*) {
    for (int waited = 0;; waited += 1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        if (waited >= 30 && renderHealthy() && (wifiConnected() || wifiApActive())) {
            esp_ota_mark_app_valid_cancel_rollback();
            ESP_LOGI(TAG, "firmware validé");
            vTaskDelete(nullptr);
        }
    }
}

void otaStartValidationWatch() {
    esp_ota_img_states_t st;
    const esp_partition_t* running = esp_ota_get_running_partition();
    if (esp_ota_get_state_partition(running, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
        ESP_LOGI(TAG, "nouveau firmware en attente de validation");
        xTaskCreate(validationTask, "otaval", 3072, nullptr, 2, nullptr);
    }
}
