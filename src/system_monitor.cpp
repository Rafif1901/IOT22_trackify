#include "system_monitor.h"
#include "spotify_client.h"
#include "wifi_manager.h"
#include "config.h"
#include <WiFi.h>

struct MonitoredTask{
  TaskHandle_t handle;
  const char *name;
  uint32_t stackBytes;
  bool warned; //peringatan stack hanya dicetak sekali, bukan di tiap laporan
};

static MonitoredTask tasks[HEALTH_MAX_TASKS];
static uint8_t taskCount = 0;
static TaskHandle_t healthTaskHandle = NULL;
static bool heapWarned = false;

void initSystemMonitor(){
  taskCount = 0;
  heapWarned = false;
}

void systemMonitorRegisterTask(TaskHandle_t handle, const char *name, uint32_t stackBytes){
  if(handle == NULL || taskCount >= HEALTH_MAX_TASKS){
    return;
  }
  tasks[taskCount++] = {handle, name, stackBytes, false};
}

void systemMonitorRequestReport(){
  if(healthTaskHandle != NULL){
    xTaskNotifyGive(healthTaskHandle);
  }
}

static void formatUptime(char *out, size_t size, uint32_t seconds){
  uint32_t days = seconds / 86400;
  uint32_t h = (seconds / 3600) % 24;
  uint32_t m = (seconds / 60) % 60;
  uint32_t s = seconds % 60;
  if(days > 0){
    snprintf(out, size, "%lud %02lu:%02lu:%02lu", (unsigned long)days, (unsigned long)h, (unsigned long)m, (unsigned long)s);
  }
  else{
    snprintf(out, size, "%02lu:%02lu:%02lu", (unsigned long)h, (unsigned long)m, (unsigned long)s);
  }
}

//Peringatan dicetak saat kondisi BARU terjadi, dan dicatat lagi saat pulih
static void checkThresholds(uint32_t freeHeap){
  for(uint8_t i = 0; i < taskCount; i++){
    //Di ESP32 (ESP-IDF), high water mark sudah dalam byte
    uint32_t freeStack = uxTaskGetStackHighWaterMark(tasks[i].handle);
    bool low = freeStack < HEALTH_STACK_WARN_BYTES;
    if(low && !tasks[i].warned){
      Serial.printf("[Health] [WARN] Stack %s tinggal %lu byte (dari %lu)! Naikkan ukuran stack task ini.\n",
        tasks[i].name, (unsigned long)freeStack, (unsigned long)tasks[i].stackBytes);
    }
    tasks[i].warned = low;
  }

  bool lowHeap = freeHeap < HEALTH_HEAP_WARN_BYTES;
  if(lowHeap && !heapWarned){
    Serial.printf("[Health] [WARN] Free heap tinggal %lu byte! Kemungkinan memory leak.\n", (unsigned long)freeHeap);
  }
  else if(!lowHeap && heapWarned){
    Serial.printf("[Health] Free heap kembali normal (%lu byte)\n", (unsigned long)freeHeap);
  }
  heapWarned = lowHeap;
}

static void printReport(){
  uint32_t freeHeap = ESP.getFreeHeap();
  uint32_t minHeap = ESP.getMinFreeHeap();   //titik terendah sejak boot
  uint32_t maxBlock = ESP.getMaxAllocHeap(); //blok terbesar (indikator fragmentasi)
  bool wifiUp = WiFi.status() == WL_CONNECTED;
  int rssi = wifiUp ? WiFi.RSSI() : 0;

  char uptime[24];
  formatUptime(uptime, sizeof(uptime), millis() / 1000);
  Serial.printf("\n[Health] up %s | heap %lu B (min %lu, max block %lu)\n",
    uptime, (unsigned long)freeHeap, (unsigned long)minHeap, (unsigned long)maxBlock);
  Serial.printf("[Health] WiFi %s (RSSI %d dBm), reconnect %lu | token refresh %lu\n",
    wifiUp ? "up" : "down", rssi,
    (unsigned long)wifiGetReconnectCount(),
    (unsigned long)spotifyGetTokenRefreshCount());
  Serial.print("[Health] stack free (byte):");
  for(uint8_t i = 0; i < taskCount; i++){
    Serial.printf(" %s=%lu/%lu", tasks[i].name,
      (unsigned long)uxTaskGetStackHighWaterMark(tasks[i].handle), (unsigned long)tasks[i].stackBytes);
  }
  Serial.println();

  checkThresholds(freeHeap);
}

void HealthTask(void * pvParameters){
  healthTaskHandle = xTaskGetCurrentTaskHandle();

  //Laporan pertama setelah semua task sempat jalan, lalu periodik.
  //Perintah "health" (notifikasi) membuat laporan saat itu juga.
  uint32_t nextReportMs = millis() + HEALTH_FIRST_REPORT_MS;
  while(true){
    bool requested = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(HEALTH_TICK_MS)) > 0;
    wifiMaintain();

    if(requested || (int32_t)(millis() - nextReportMs) >= 0){
      printReport();
      nextReportMs = millis() + HEALTH_REPORT_MS;
    }
  }
}
