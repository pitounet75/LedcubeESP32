// WiFi : station si identifiants en NVS, sinon (ou après 15 s d'échec, ou appui long BOOT)
// point d'accès ouvert LedCube-XXXX avec DNS captif. mDNS <hostname>.local.
#pragma once
#include <string>

void wifiStart(const std::string& hostname, int statusLedPin, int bootButtonPin);
bool wifiSaveCredentials(const std::string& ssid, const std::string& pass);  // redémarrer ensuite
bool wifiConnected();
bool wifiApActive();
std::string wifiStatusJson();
