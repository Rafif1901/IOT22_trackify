#include "power_manager.h"
#include "shared_resources.h"
#include "display_ui.h"
#include "buzzer_feedback.h"
#include "wifi_manager.h"
#include "config.h"
#include <esp_sleep.h>
#include <driver/gpio.h>

void initPowerManager(){
  pinMode(BTN_SLEEP_PIN, INPUT_PULLUP);
}

void PowerTask(void * pvParameters){
  TickType_t prevWakeTime = xTaskGetTickCount();
  const TickType_t interval = pdMS_TO_TICKS(50);

  int lastSleepBtn = HIGH;
  uint32_t lastDebounceTime = 0;

  while(true){
    uint32_t now = millis();
    int readBtn = digitalRead(BTN_SLEEP_PIN);

    if(readBtn != lastSleepBtn && (now - lastDebounceTime) > DEBOUNCE_MS){
      lastDebounceTime = now;
      lastSleepBtn = readBtn;

      if(readBtn == LOW){
        Serial.printf("[%lu] PowerTask : Entering Light Sleep...\n", xTaskGetTickCount());
        displayShowSleepScreen();
        vTaskDelay(pdMS_TO_TICKS(400));
        displaySetBacklight(false);

        // Tunggu tombol dilepas agar tidak langsung wake-up
        while(digitalRead(BTN_SLEEP_PIN) == LOW){
          vTaskDelay(pdMS_TO_TICKS(20));
        }
        vTaskDelay(pdMS_TO_TICKS(100));

        // WiFi dimatikan dulu, koneksi tidak bertahan selama Light Sleep
        wifiPrepareForSleep();

        gpio_wakeup_enable((gpio_num_t)BTN_SLEEP_PIN, GPIO_INTR_LOW_LEVEL);
        esp_sleep_enable_gpio_wakeup();
        Serial.flush();

        esp_light_sleep_start();

        // Eksekusi berlanjut di sini setelah wake-up
        gpio_wakeup_disable((gpio_num_t)BTN_SLEEP_PIN);
        wifiResumeAfterSleep();
        while(digitalRead(BTN_SLEEP_PIN) == LOW){
          vTaskDelay(pdMS_TO_TICKS(20));
        }
        vTaskDelay(pdMS_TO_TICKS(100));

        displaySetBacklight(true);
        if(xSemaphoreTake(mutexState, pdMS_TO_TICKS(100)) == pdTRUE){
          globalPlayerState.stateDirty = true;
          xSemaphoreGive(mutexState);
        }

        buzzerBeep(1);
        Serial.printf("[%lu] PowerTask : System wakes up from Light Sleep!\n", xTaskGetTickCount());
        lastSleepBtn = HIGH;
        prevWakeTime = xTaskGetTickCount();
      }
    }

    vTaskDelayUntil(&prevWakeTime, interval);
  }
}