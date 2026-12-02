#include "buzzer_feedback.h"
#include "shared_resources.h"
#include "config.h"

static volatile uint8_t beepRemaining = 0;
static volatile bool buzzerIsOn = false;

static void buzzerTimerCallback(TimerHandle_t xTimer){
  if(buzzerIsOn){
    digitalWrite(BUZZER_PIN, LOW);
    buzzerIsOn = false;
    if(beepRemaining > 0){
      beepRemaining--;
    }
    if(beepRemaining > 0){
      xTimerStart(buzzerTimerHandle, 0);
    }
  }
  else{
    if(beepRemaining > 0){
      digitalWrite(BUZZER_PIN, HIGH);
      buzzerIsOn = true;
      xTimerStart(buzzerTimerHandle, 0);
    }
  }
}

bool initBuzzerFeedback(){
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);

  buzzerTimerHandle = xTimerCreate(
    "BuzzerTimer",
    pdMS_TO_TICKS(BUZZER_PULSE_MS),
    pdFALSE,
    (void*)0,
    buzzerTimerCallback
  );

  if(buzzerTimerHandle == NULL){
    Serial.println("[Init] Failed to create buzzerTimerHandle");
    return false;
  }
  return true;
}

void buzzerBeep(uint8_t count){
  if(buzzerTimerHandle == NULL || count == 0){
    return;
  }
  beepRemaining = count;
  buzzerIsOn = true;
  digitalWrite(BUZZER_PIN, HIGH);
  xTimerReset(buzzerTimerHandle, 0);
}