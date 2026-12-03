#include "shared_resources.h"
#include "config.h"
#include <string.h>

QueueHandle_t command_queue = NULL;
QueueHandle_t song_queue = NULL;
SemaphoreHandle_t mutexState = NULL;
SemaphoreHandle_t mutexDisplay = NULL;
TimerHandle_t modeTimerHandle = NULL;
TimerHandle_t buzzerTimerHandle = NULL;
PlayerState globalPlayerState;

bool initSharedResources(){
  memset(&globalPlayerState, 0, sizeof(PlayerState));
  snprintf(globalPlayerState.currentTitle, TITLE_MAX_LEN, "No Song");
  snprintf(globalPlayerState.currentArtist, ARTIST_MAX_LEN, "-");
  globalPlayerState.isPlaying = false;
  globalPlayerState.volume = VOL_DEFAULT;
  globalPlayerState.activeMode = MODE_PLAYBACK;
  globalPlayerState.queuedCount = 0;
  globalPlayerState.stateDirty = true;

  command_queue = xQueueCreate(CMD_QUEUE_CAP, sizeof(CommandData));
  song_queue = xQueueCreate(SONG_QUEUE_CAP, sizeof(SongRequest));
  mutexState = xSemaphoreCreateMutex();
  mutexDisplay = xSemaphoreCreateMutex();

  if(command_queue == NULL || song_queue == NULL || mutexState == NULL || mutexDisplay == NULL){
    Serial.println("[Init] Failed to create Queue or Mutex, heap may be empty");
    return false;
  }

  Serial.printf("[Init] Command Queue Created (capacity: %d)\n", CMD_QUEUE_CAP);
  Serial.printf("[Init] Song Queue Created (capacity: %d)\n", SONG_QUEUE_CAP);
  return true;
}

uint32_t getPlaybackPositionMs(const PlayerState &state){
  uint32_t position = state.positionMs;
  if(state.isPlaying){
    position += millis() - state.positionStampMs;
  }
  return (position > state.durationMs) ? state.durationMs : position;
}

const char* getModeName(ButtonMode mode){
  switch(mode){
    case MODE_PLAYBACK:
      return "PLAYBACK";
    case MODE_TRACK:
      return "TRACK";
    case MODE_VOLUME:
      return "VOLUME";
    default:
      return "UNKNOWN";
  }
}

const char* getCommandName(CommandType cmd){
  switch(cmd){
    case CMD_PLAY:
      return "PLAY";
    case CMD_PAUSE:
      return "PAUSE";
    case CMD_NEXT:
      return "NEXT TRACK";
    case CMD_PREV:
      return "PREV TRACK";
    case CMD_VOL_UP:
      return "VOL UP";
    case CMD_VOL_DOWN:
      return "VOL DOWN";
    default:
      return "UNKNOWN";
  }
}