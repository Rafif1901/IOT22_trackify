#include "button_mode.h"
#include "shared_resources.h"
#include "buzzer_feedback.h"
#include "app_types.h"
#include "config.h"

static void modeTimerCallback(TimerHandle_t xTimer){
  if(xSemaphoreTake(mutexState, pdMS_TO_TICKS(50)) == pdTRUE){
    if(globalPlayerState.activeMode == MODE_PLAYBACK){
      globalPlayerState.activeMode = MODE_TRACK;
    }
    else if(globalPlayerState.activeMode == MODE_TRACK){
      globalPlayerState.activeMode = MODE_VOLUME;
    }
    else{
      globalPlayerState.activeMode = MODE_PLAYBACK;
    }
    globalPlayerState.stateDirty = true;
    const char* modeStr = getModeName(globalPlayerState.activeMode);
    xSemaphoreGive(mutexState);

    buzzerBeep(1);
    Serial.printf("[%lu] ModeTimer : Mode changed to -> %s\n",
      xTaskGetTickCount(), modeStr);
  }
}

static void sendButtonCommand(uint8_t btnIndex){
  ButtonMode currentMode = MODE_PLAYBACK;

  if(xSemaphoreTake(mutexState, pdMS_TO_TICKS(50)) == pdTRUE){
    currentMode = globalPlayerState.activeMode;
    xSemaphoreGive(mutexState);
  }

  CommandData cmd;
  snprintf(cmd.source, sizeof(cmd.source), "Button");

  if(currentMode == MODE_PLAYBACK){
    cmd.type = (btnIndex == 1) ? CMD_PLAY : CMD_PAUSE;
  }
  else if(currentMode == MODE_TRACK){
    cmd.type = (btnIndex == 1) ? CMD_NEXT : CMD_PREV;
  }
  else{
    cmd.type = (btnIndex == 1) ? CMD_VOL_UP : CMD_VOL_DOWN;
  }

  if(xQueueSend(command_queue, &cmd, 0) != pdPASS){
    Serial.println("[ButtonModeTask] Queue command is full!");
  }
}

bool initButtonMode(){
  pinMode(BTN_ACT1_PIN, INPUT_PULLUP);
  pinMode(BTN_ACT2_PIN, INPUT_PULLUP);
  pinMode(BTN_MODE_PIN, INPUT_PULLUP);

  modeTimerHandle = xTimerCreate(
    "ModeTimer",
    pdMS_TO_TICKS(MODE_HOLD_MS),
    pdFALSE,
    (void*)0,
    modeTimerCallback
  );

  if(modeTimerHandle == NULL){
    Serial.println("[Init] Failed to create modeTimerHandle");
    return false;
  }
  return true;
}

void ButtonModeTask(void * pvParameters){
  TickType_t prevWakeTime = xTaskGetTickCount();
  const TickType_t interval = pdMS_TO_TICKS(20);

  int lastAct1 = HIGH;
  int lastAct2 = HIGH;
  int lastMode = HIGH;
  uint32_t lastTimeAct1 = 0;
  uint32_t lastTimeAct2 = 0;
  uint32_t lastTimeMode = 0;

  while(true){
    uint32_t now = millis();

    int readAct1 = digitalRead(BTN_ACT1_PIN);
    if(readAct1 != lastAct1 && (now - lastTimeAct1) > DEBOUNCE_MS){
      lastTimeAct1 = now;
      lastAct1 = readAct1;
      if(readAct1 == LOW){
        sendButtonCommand(1);
      }
    }

    int readAct2 = digitalRead(BTN_ACT2_PIN);
    if(readAct2 != lastAct2 && (now - lastTimeAct2) > DEBOUNCE_MS){
      lastTimeAct2 = now;
      lastAct2 = readAct2;
      if(readAct2 == LOW){
        sendButtonCommand(2);
      }
    }

    int readMode = digitalRead(BTN_MODE_PIN);
    if(readMode != lastMode && (now - lastTimeMode) > DEBOUNCE_MS){
      lastTimeMode = now;
      lastMode = readMode;
      if(readMode == LOW){
        xTimerStart(modeTimerHandle, 0);
      }
      else{
        if(xTimerIsTimerActive(modeTimerHandle) != pdFALSE){
          xTimerStop(modeTimerHandle, 0);
          Serial.printf("[%lu] ButtonModeTask : Hold %d ms to change mode\n",
            xTaskGetTickCount(), MODE_HOLD_MS);
        }
      }
    }

    vTaskDelayUntil(&prevWakeTime, interval);
  }
}