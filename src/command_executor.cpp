#include "command_executor.h"
#include "shared_resources.h"
#include "spotify_client.h"
#include "buzzer_feedback.h"
#include "display_ui.h"
#include "app_types.h"
#include "config.h"
#include <string.h>

//Buffer cover di luar stack task (8 KB)
static uint8_t coverBuf[COVER_MAX_BYTES];
static char shownCoverUrl[COVER_URL_MAX_LEN] = "";

//Dipanggil saat memegang mutexState
static void setPlaybackPosition(uint32_t positionMs){
  globalPlayerState.positionMs = positionMs;
  globalPlayerState.positionStampMs = millis();
}

//Download cover hanya jika URL berubah, lalu kirim ke layar
static void updateCover(const char *url){
  if(strcmp(url, shownCoverUrl) == 0){
    return;
  }
  snprintf(shownCoverUrl, sizeof(shownCoverUrl), "%s", url);

  size_t len = 0;
  if(url[0] != '\0' && spotifyDownloadCover(url, coverBuf, sizeof(coverBuf), len)){
    displaySetCover(coverBuf, len);
  }
  else{
    displaySetCover(NULL, 0);
  }
}

//Update state dari data lagu Spotify
static void applyTrack(const SpotifyTrack &track, bool isPlaying, uint32_t progressMs){
  updateCover(track.coverUrl);
  if(xSemaphoreTake(mutexState, portMAX_DELAY) == pdTRUE){
    snprintf(globalPlayerState.currentTitle, TITLE_MAX_LEN, "%s", track.title);
    snprintf(globalPlayerState.currentArtist, ARTIST_MAX_LEN, "%s", track.artist);
    globalPlayerState.durationMs = track.durationMs;
    globalPlayerState.isPlaying = isPlaying;
    setPlaybackPosition(progressMs);
    globalPlayerState.stateDirty = true;
    xSemaphoreGive(mutexState);
  }
}

static void updateQueuedCount(){
  if(xSemaphoreTake(mutexState, portMAX_DELAY) == pdTRUE){
    globalPlayerState.queuedCount = (uint8_t)uxQueueMessagesWaiting(song_queue);
    globalPlayerState.stateDirty = true;
    xSemaphoreGive(mutexState);
  }
}

//Ambil lagu dari song_queue, cari URI-nya, lalu putar di Spotify
static bool playNextFromQueue(){
  SongRequest req;
  if(xQueueReceive(song_queue, &req, 0) != pdPASS){
    return false;
  }
  updateQueuedCount();

  SpotifyTrack track;
  if(!spotifySearchTrack(req.title, req.artist, track)){
    Serial.printf("  -> [WARN] Song not found on Spotify: %s | %s\n", req.title, req.artist);
    buzzerBeep(2);
    return true;
  }
  if(!spotifyPlayUri(track.uri)){
    buzzerBeep(2);
    return true;
  }

  applyTrack(track, true, 0);
  Serial.printf("  -> Play from queue: %s - %s (remainder: %u)\n",
    track.title, track.artist, (unsigned)uxQueueMessagesWaiting(song_queue));
  return true;
}

static bool setVolume(int delta){
  int volume = VOL_DEFAULT;
  if(xSemaphoreTake(mutexState, portMAX_DELAY) == pdTRUE){
    volume = globalPlayerState.volume;
    xSemaphoreGive(mutexState);
  }
  volume = constrain(volume + delta, VOL_MIN, VOL_MAX);

  if(!spotifySetVolume(volume)){
    return false;
  }
  if(xSemaphoreTake(mutexState, portMAX_DELAY) == pdTRUE){
    globalPlayerState.volume = volume;
    globalPlayerState.stateDirty = true;
    xSemaphoreGive(mutexState);
  }
  Serial.printf("  -> Volume: %d%%\n", volume);
  return true;
}

static void setPlaying(bool playing){
  if(xSemaphoreTake(mutexState, portMAX_DELAY) == pdTRUE){
    setPlaybackPosition(getPlaybackPositionMs(globalPlayerState));
    globalPlayerState.isPlaying = playing;
    globalPlayerState.stateDirty = true;
    xSemaphoreGive(mutexState);
  }
}

//Request HTTPS dilakukan tanpa memegang mutexState agar task lain tidak tertahan
static bool executeCommand(CommandType type){
  bool hasSong = false;
  if(xSemaphoreTake(mutexState, portMAX_DELAY) == pdTRUE){
    hasSong = globalPlayerState.durationMs > 0;
    xSemaphoreGive(mutexState);
  }

  switch(type){
    case CMD_PLAY:
      if(!hasSong && playNextFromQueue()){
        return true;
      }
      if(!spotifyPlay()){
        return false;
      }
      setPlaying(true);
      Serial.println("  -> Status: PLAYING");
      return true;

    case CMD_PAUSE:
      if(!spotifyPause()){
        return false;
      }
      setPlaying(false);
      Serial.println("  -> Status: PAUSED");
      return true;

    case CMD_NEXT:
      if(playNextFromQueue()){
        return true;
      }
      Serial.println("  -> Song queue empty, skip Spotify track");
      return spotifyNext();

    case CMD_PREV:
      Serial.println("  -> Previous Spotify track");
      return spotifyPrevious();

    case CMD_VOL_UP:
      return setVolume(VOL_STEP);

    case CMD_VOL_DOWN:
      return setVolume(-VOL_STEP);
  }
  return false;
}

//Polling /me/player untuk sinkron judul, artis, status, posisi, dan volume
static void syncNowPlaying(){
  static bool lastOk = true;
  SpotifyPlayback pb;
  bool wifi = spotifyIsWiFiConnected();
  bool ok = wifi && spotifyGetPlayback(pb);

  if(ok != lastOk){
    Serial.printf("[Spotify] Now Playing sync %s\n", ok ? "restored" : "failed");
    lastOk = ok;
  }

  if(ok && pb.hasTrack){
    applyTrack(pb.track, pb.isPlaying, pb.progressMs);
  }

  if(xSemaphoreTake(mutexState, portMAX_DELAY) == pdTRUE){
    if(ok && !pb.active && globalPlayerState.isPlaying){
      setPlaybackPosition(getPlaybackPositionMs(globalPlayerState));
      globalPlayerState.isPlaying = false;
      globalPlayerState.stateDirty = true;
    }
    if(ok && pb.volume >= 0 && pb.volume != globalPlayerState.volume){
      globalPlayerState.volume = pb.volume;
      globalPlayerState.stateDirty = true;
    }
    if(wifi != globalPlayerState.wifiConnected){
      globalPlayerState.wifiConnected = wifi;
      globalPlayerState.stateDirty = true;
    }
    xSemaphoreGive(mutexState);
  }
}

void CommandExecutorTask(void * pvParameters){
  CommandData receivedCmd;
  uint32_t nextSyncMs = millis();
  Serial.println("[CommandExecutorTask] Set to receive commands.");

  while(true){
    //Tunggu perintah, kalau timeout berarti saatnya polling Now Playing
    int32_t waitMs = (int32_t)(nextSyncMs - millis());
    TickType_t wait = (waitMs > 0) ? pdMS_TO_TICKS(waitMs) : 0;

    if(xQueueReceive(command_queue, &receivedCmd, wait) == pdPASS){
      Serial.printf("\n[%lu] Executor received [%s] from %s\n",
        xTaskGetTickCount(),
        getCommandName(receivedCmd.type),
        receivedCmd.source);

      if(!executeCommand(receivedCmd.type)){
        Serial.println("  -> [ERR] Spotify request failed");
        buzzerBeep(2);
      }
      nextSyncMs = millis() + SPOTIFY_POST_CMD_POLL_MS;
    }

    if((int32_t)(millis() - nextSyncMs) >= 0){
      syncNowPlaying();
      nextSyncMs = millis() + SPOTIFY_POLL_MS;
    }
  }
}
