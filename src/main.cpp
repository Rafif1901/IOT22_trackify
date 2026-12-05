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

const uint32_t STACK_WORDS = 4096;
const uint32_t STACK_COMMAND = 10240; //TLS + JSON butuh stack lebih besar

TaskHandle_t xCommandTaskHandle = NULL;
TaskHandle_t xSerialTaskHandle = NULL;
TaskHandle_t xButtonTaskHandle = NULL;
TaskHandle_t xDisplayTaskHandle = NULL;
TaskHandle_t xPowerTaskHandle = NULL;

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

  Serial.println("[Init] All task successfully created.\n");
}

void loop(){
  vTaskDelay(portMAX_DELAY);
}