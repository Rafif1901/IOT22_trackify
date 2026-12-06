#include "wifi_manager.h"
#include "secrets.h"
#include "config.h"
#include <WiFi.h>

static volatile bool sleeping = false;        //true antara wifiPrepareForSleep() dan wifiResumeAfterSleep()
static uint32_t lastBeginMs = 0;              //kapan WiFi.begin() terakhir dipanggil
static uint32_t disconnectedSinceMs = 0;
static bool lastConnected = false;
static bool everConnected = false;
static volatile uint32_t reconnectCount = 0;  //berapa kali tersambung LAGI setelah sempat putus

static void beginConnection(){
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  lastBeginMs = millis();
}

uint32_t wifiGetReconnectCount(){
  return reconnectCount;
}

//Auto-reconnect bawaan ESP32 kadang macet (mis. router restart / sinyal hilang lama).
//Kalau masih putus WIFI_RECOVER_MS setelah percobaan terakhir, koneksi dimulai ulang dari awal.
void wifiMaintain(){
  if(sleeping){
    return;
  }

  bool connected = WiFi.status() == WL_CONNECTED;
  uint32_t now = millis();

  if(connected != lastConnected){
    lastConnected = connected;
    if(connected){
      if(everConnected){
        reconnectCount++;
      }
      everConnected = true;
      Serial.printf("[WiFi] Connected (IP %s, RSSI %d dBm)\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
    }
    else{
      disconnectedSinceMs = now;
      Serial.println("[WiFi] Disconnected");
    }
  }

  if(connected || now - lastBeginMs < WIFI_RECOVER_MS){
    return;
  }
  Serial.printf("[WiFi] Still disconnected after %lu s, restarting connection...\n",
    (unsigned long)((now - disconnectedSinceMs) / 1000));
  WiFi.disconnect();
  beginConnection();
}

//ESP-IDF tidak mempertahankan koneksi WiFi selama Light Sleep, jadi dimatikan dulu dengan rapi
void wifiPrepareForSleep(){
  sleeping = true;
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
}

void wifiResumeAfterSleep(){
  WiFi.mode(WIFI_STA);
  beginConnection();
  sleeping = false;
  Serial.println("[WiFi] Reconnecting after sleep...");
}
