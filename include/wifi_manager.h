#pragma once
#include <Arduino.h>

//Fase 7: menjaga koneksi WiFi. Koneksi awal tetap lewat spotifyConnectWiFi() (Fase 5).

//Dipanggil PowerTask sebelum/sesudah Light Sleep (WiFi harus dimatikan sebelum sleep)
void wifiPrepareForSleep();
void wifiResumeAfterSleep();
