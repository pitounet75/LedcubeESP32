// Mise à jour du firmware par HTTP, avec retour arrière automatique si le nouveau firmware
// ne se déclare pas valide (rendu + WiFi OK pendant 30 s).
#pragma once
#include "esp_http_server.h"

esp_err_t otaHandleUpload(httpd_req_t* req);   // POST /api/ota (corps = firmware.bin)
void otaStartValidationWatch();                // à appeler une fois au boot
