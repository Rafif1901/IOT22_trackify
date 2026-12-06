#pragma once
#include <Arduino.h>

//Fase 7: monitoring kesehatan sistem (stack tiap task, heap, uptime, WiFi, token Spotify).
//HealthTask mencetak laporan [Health] ke Serial Monitor tiap HEALTH_REPORT_MS, dan
//mencetak [WARN] kalau sisa stack atau heap di bawah ambang batas.
//HealthTask juga memanggil wifiMaintain() tiap detik untuk memulihkan WiFi yang putus.

void initSystemMonitor();

//Daftarkan task yang mau dipantau (panggil di setup() setelah xTaskCreatePinnedToCore).
//stackBytes = ukuran stack saat task dibuat, untuk ditampilkan di laporan.
void systemMonitorRegisterTask(TaskHandle_t handle, const char *name, uint32_t stackBytes);

//Minta laporan dibuat secepatnya (non-blocking, aman dari task mana pun)
void systemMonitorRequestReport();

void HealthTask(void * pvParameters);
