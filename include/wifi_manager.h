#pragma once
#include <Arduino.h>

//Fase 7: menjaga koneksi WiFi. Koneksi awal tetap lewat spotifyConnectWiFi() (Fase 5).

//Dipanggil HealthTask tiap detik: catat putus/sambung, mulai ulang koneksi kalau putus terlalu lama
void wifiMaintain();
uint32_t wifiGetReconnectCount(); //jumlah tersambung ulang setelah sempat putus (termasuk setelah sleep)

//Dipanggil PowerTask sebelum/sesudah Light Sleep (WiFi harus dimatikan sebelum sleep)
void wifiPrepareForSleep();
void wifiResumeAfterSleep();
