#pragma once
#include <Arduino.h>
#include "app_types.h"

extern QueueHandle_t command_queue;
extern QueueHandle_t song_queue;
extern SemaphoreHandle_t mutexState;
extern SemaphoreHandle_t mutexDisplay;
extern TimerHandle_t modeTimerHandle;
extern TimerHandle_t buzzerTimerHandle;
extern PlayerState globalPlayerState;

bool initSharedResources();
uint32_t getPlaybackPositionMs(const PlayerState &state);
const char* getModeName(ButtonMode mode);
const char* getCommandName(CommandType cmd);