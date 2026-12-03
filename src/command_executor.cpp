#include "command_executor.h"
#include "shared_resources.h"
#include "app_types.h"
#include "config.h"
#include <string.h>

static void setPlaybackPosition(uint32_t positionMs){
  globalPlayerState.positionMs = positionMs;
  globalPlayerState.positionStampMs = millis();
}

static bool loadNextSongFromQueue(){
  SongRequest nextSong;
  if(xQueueReceive(song_queue, &nextSong, 0) == pdPASS){
    snprintf(globalPlayerState.currentTitle, TITLE_MAX_LEN, "%s", nextSong.title);
    snprintf(globalPlayerState.currentArtist, ARTIST_MAX_LEN, "%s", nextSong.artist);
    globalPlayerState.isPlaying = true;
    globalPlayerState.durationMs = SONG_DUMMY_DURATION_MS;
    setPlaybackPosition(0);
    globalPlayerState.queuedCount = (uint8_t)uxQueueMessagesWaiting(song_queue);
    return true;
  }
  return false;
}

void CommandExecutorTask(void * pvParameters){
  CommandData receivedCmd;
  Serial.println("[CommandExecutorTask] Set to receive commands.");

  while(true){
    if(xQueueReceive(command_queue, &receivedCmd, portMAX_DELAY) == pdPASS){
      if(xSemaphoreTake(mutexState, portMAX_DELAY) == pdTRUE){
        Serial.printf("\n[%lu] Executor received [%s] from %s\n",
          xTaskGetTickCount(),
          getCommandName(receivedCmd.type),
          receivedCmd.source);

        switch(receivedCmd.type){
          case CMD_PLAY:
            if(strcmp(globalPlayerState.currentTitle, "No Song") == 0){
              if(loadNextSongFromQueue()){
                Serial.printf("  -> Play from queue: %s - %s (remainder: %u)\n",
                  globalPlayerState.currentTitle,
                  globalPlayerState.currentArtist,
                  globalPlayerState.queuedCount);
              }
              else{
                globalPlayerState.isPlaying = true;
                Serial.println("  -> Status: PLAYING (dummy, no songs in the queue yet)");
              }
            }
            else{
              setPlaybackPosition(getPlaybackPositionMs(globalPlayerState));
              globalPlayerState.isPlaying = true;
              Serial.printf("  -> Resume: %s - %s\n",
                globalPlayerState.currentTitle,
                globalPlayerState.currentArtist);
            }
            break;

          case CMD_PAUSE:
            setPlaybackPosition(getPlaybackPositionMs(globalPlayerState));
            globalPlayerState.isPlaying = false;
            Serial.println("  -> Status: PAUSED");
            break;

          case CMD_NEXT:
            if(loadNextSongFromQueue()){
              Serial.printf("  -> Next from queue: %s - %s (remainder: %u)\n",
                globalPlayerState.currentTitle,
                globalPlayerState.currentArtist,
                globalPlayerState.queuedCount);
            }
            else{
              Serial.println("  -> empty song queue, skip to the next Spotify track (dummy)");
            }
            break;

          case CMD_PREV:
            setPlaybackPosition(0);
            Serial.printf("  -> Rewind / Previous track: %s\n", globalPlayerState.currentTitle);
            break;

          case CMD_VOL_UP:
            globalPlayerState.volume = globalPlayerState.volume + VOL_STEP;
            if(globalPlayerState.volume > VOL_MAX){
              globalPlayerState.volume = VOL_MAX;
            }
            Serial.printf("  -> Volume up: %d%%\n", globalPlayerState.volume);
            break;

          case CMD_VOL_DOWN:
            globalPlayerState.volume = globalPlayerState.volume - VOL_STEP;
            if(globalPlayerState.volume < VOL_MIN){
              globalPlayerState.volume = VOL_MIN;
            }
            Serial.printf("  -> Volume down: %d%%\n", globalPlayerState.volume);
            break;
        }

        globalPlayerState.stateDirty = true;
        xSemaphoreGive(mutexState);
      }
    }
  }
}