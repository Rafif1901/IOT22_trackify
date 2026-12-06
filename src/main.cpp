#include <Arduino.h>
#include "config.h"
#include "shared_resources.h"
#include "command_executor.h"
#include "serial_input.h"
#include "buzzer_feedback.h"
#include "button_mode.h"
#include "display_ui.h"
#include "power_manager.h"
#include "spotify_client.h"
#include "system_monitor.h"

const uint32_t STACK_WORDS = 4096;
const uint32_t STACK_COMMAND = 10240; //TLS + JSON butuh stack lebih besar

TaskHandle_t xCommandTaskHandle = NULL;
TaskHandle_t xSerialTaskHandle = NULL;
TaskHandle_t xButtonTaskHandle = NULL;
TaskHandle_t xDisplayTaskHandle = NULL;
TaskHandle_t xPowerTaskHandle = NULL;
TaskHandle_t xHealthTaskHandle = NULL;

void setup(){
  Serial.begin(SERIAL_BAUD);
  vTaskDelay(pdMS_TO_TICKS(300));
  Serial.println("\n=== TRACKIFY IoT Controller ===");

  if(!initSharedResources()){
    while(1);
  }
  if(!initBuzzerFeedback()){
    while(1);
  }
  if(!initButtonMode()){
    while(1);
  }

  initDisplayUI();
  initPowerManager();
  initSystemMonitor();

  //Koneksi awal WiFi & Spotify, jika gagal tetap jalan (perintah akan gagal + 2x beep)
  if(spotifyConnectWiFi()){
    spotifyRefreshAccessToken();
  }

  const UBaseType_t PRIO_COMMAND = 3;
  const UBaseType_t PRIO_BUTTON = 2;
  const UBaseType_t PRIO_POWER = 2;
  const UBaseType_t PRIO_SERIAL = 1;
  const UBaseType_t PRIO_DISPLAY = 1;

  xTaskCreatePinnedToCore(CommandExecutorTask, "COMMAND", STACK_COMMAND, NULL, PRIO_COMMAND, &xCommandTaskHandle, 1);
  xTaskCreatePinnedToCore(ButtonModeTask, "BUTTON", STACK_WORDS, NULL, PRIO_BUTTON, &xButtonTaskHandle, 1);
  xTaskCreatePinnedToCore(PowerTask, "POWER", STACK_WORDS, NULL, PRIO_POWER, &xPowerTaskHandle, 1);
  xTaskCreatePinnedToCore(InputSerialTask, "SERIAL", STACK_WORDS, NULL, PRIO_SERIAL, &xSerialTaskHandle, 0);
  xTaskCreatePinnedToCore(DisplayTask, "DISPLAY", STACK_WORDS, NULL, PRIO_DISPLAY, &xDisplayTaskHandle, 0);

  //Fase 7: HealthTask memantau sisa stack semua task di atas + heap (prio terendah, core 0)
  const UBaseType_t PRIO_HEALTH = 1;
  xTaskCreatePinnedToCore(HealthTask, "HEALTH", HEALTH_STACK_BYTES, NULL, PRIO_HEALTH, &xHealthTaskHandle, 0);

  systemMonitorRegisterTask(xCommandTaskHandle, "COMMAND", STACK_COMMAND);
  systemMonitorRegisterTask(xButtonTaskHandle, "BUTTON", STACK_WORDS);
  systemMonitorRegisterTask(xPowerTaskHandle, "POWER", STACK_WORDS);
  systemMonitorRegisterTask(xSerialTaskHandle, "SERIAL", STACK_WORDS);
  systemMonitorRegisterTask(xDisplayTaskHandle, "DISPLAY", STACK_WORDS);
  systemMonitorRegisterTask(xHealthTaskHandle, "HEALTH", HEALTH_STACK_BYTES);

  Serial.println("[Init] All task successfully created.\n");
}

void loop(){
  vTaskDelay(portMAX_DELAY);
}