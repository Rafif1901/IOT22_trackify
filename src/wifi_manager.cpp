#include "wifi_manager.h"
#include "secrets.h"
#include "config.h"
#include <WiFi.h>

static volatile bool sleeping = false; //true antara wifiPrepareForSleep() dan wifiResumeAfterSleep()

//ESP-IDF tidak mempertahankan koneksi WiFi selama Light Sleep, jadi dimatikan dulu dengan rapi
void wifiPrepareForSleep(){
  sleeping = true;
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
}

void wifiResumeAfterSleep(){
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  sleeping = false;
  Serial.println("[WiFi] Reconnecting after sleep...");
}
