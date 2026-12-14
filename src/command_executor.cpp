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

//Lagu yang sudah masuk antrean Spotify tapi belum diputar, urut dari yang paling awal
static char sentUris[SONG_QUEUE_CAP][SPOTIFY_URI_MAX_LEN];
static size_t sentCount = 0;
static uint32_t lastSentMs = 0;
static uint32_t nextSendMs = 0;
static uint32_t nextQueueCheckMs = 0;
static bool deviceActive = false; //dari polling terakhir, antrean Spotify butuh perangkat aktif

static void decreaseQueuedCount(size_t amount){
  if(amount == 0){
    return;
  }
  if(xSemaphoreTake(mutexState, portMAX_DELAY) == pdTRUE){
    uint8_t count = globalPlayerState.queuedCount;
    globalPlayerState.queuedCount = (count > amount) ? count - amount : 0;
    globalPlayerState.stateDirty = true;
    xSemaphoreGive(mutexState);
  }
}

static bool isDue(uint32_t timeMs){
  return (int32_t)(millis() - timeMs) >= 0;
}

static bool canSendSong(){
  return deviceActive && uxQueueMessagesWaiting(song_queue) > 0 && isDue(nextSendMs);
}

//Kirim satu lagu dari song_queue ke antrean Spotify. Lagu baru dikeluarkan dari song_queue
//setelah terkirim atau terbukti tidak ada, jadi tidak hilang saat jaringan gagal
static bool sendSongToSpotify(){
  SongRequest req;
  if(sentCount >= SONG_QUEUE_CAP || xQueuePeek(song_queue, &req, 0) != pdPASS){
    return false;
  }

  SpotifyTrack track;
  SearchResult result = spotifySearchTrack(req.title, req.artist, track);
  if(result == SEARCH_NOT_FOUND){
    Serial.printf("[Queue] [WARN] Song not found on Spotify: %s | %s\n", req.title, req.artist);
    xQueueReceive(song_queue, &req, 0);
    decreaseQueuedCount(1);
    buzzerBeep(2);
    return false;
  }
  if(result == SEARCH_ERROR || !spotifyAddToQueue(track.uri)){
    Serial.printf("[Queue] [WARN] Failed to send, will retry: %s | %s\n", req.title, req.artist);
    nextSendMs = millis() + QUEUE_RETRY_MS;
    return false;
  }

  xQueueReceive(song_queue, &req, 0);
  snprintf(sentUris[sentCount], SPOTIFY_URI_MAX_LEN, "%s", track.uri);
  sentCount++;
  lastSentMs = millis();
  nextQueueCheckMs = lastSentMs + QUEUE_CHECK_MS;
  Serial.printf("[Queue] Added to Spotify queue: %s - %s\n", track.title, track.artist);
  return true;
}

//Lagu di antrean mulai diputar: hapus lagu itu dan semua yang ada sebelumnya
static bool removePlayedSong(const char *uri){
  for(size_t i = 0; i < sentCount; i++){
    if(strcmp(sentUris[i], uri) == 0){
      size_t removed = i + 1;
      memmove(sentUris[0], sentUris[removed], (sentCount - removed) * SPOTIFY_URI_MAX_LEN);
      sentCount -= removed;
      decreaseQueuedCount(removed);
      return true;
    }
  }
  return false;
}

//Cocokkan dengan antrean asli Spotify, untuk lagu yang lewat tanpa terlihat polling
//(next beruntun, WiFi putus, light sleep) atau dihapus dari HP
static void checkSpotifyQueue(){
  nextQueueCheckMs = millis() + QUEUE_CHECK_MS;
  bool found[SONG_QUEUE_CAP];
  if(!spotifyFindInQueue(sentUris, sentCount, found)){
    return;
  }

  size_t kept = 0;
  for(size_t i = 0; i < sentCount; i++){
    if(found[i]){
      if(kept != i){
        memcpy(sentUris[kept], sentUris[i], SPOTIFY_URI_MAX_LEN);
      }
      kept++;
    }
  }
  size_t removed = sentCount - kept;
  sentCount = kept;
  decreaseQueuedCount(removed);
}

//Dipanggil tiap polling berhasil yang punya lagu
static void syncQueue(const char *currentUri){
  static char lastUri[SPOTIFY_URI_MAX_LEN] = "";
  if(strcmp(currentUri, lastUri) != 0){
    snprintf(lastUri, sizeof(lastUri), "%s", currentUri);
    if(!removePlayedSong(currentUri)){
      nextQueueCheckMs = millis(); //pindah ke lagu di luar daftar, pastikan Q masih benar
    }
  }
  if(sentCount > 0 && isDue(nextQueueCheckMs) && isDue(lastSentMs + QUEUE_SETTLE_MS)){
    checkSpotifyQueue();
  }
}

//Pastikan lagu dari !play sudah ada di antrean Spotify sebelum skip
static bool skipToNext(){
  if(sentCount == 0 && sendSongToSpotify()){
    vTaskDelay(pdMS_TO_TICKS(EXECUTOR_IDLE_MS)); //beri waktu Spotify mencatat antrean
  }
  return spotifyNext();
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
      if(!hasSong && (sentCount > 0 || uxQueueMessagesWaiting(song_queue) > 0)){
        return skipToNext();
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
      Serial.println("  -> Next Spotify track");
      return skipToNext();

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

  deviceActive = ok && pb.active;

  if(ok && pb.hasTrack){
    applyTrack(pb.track, pb.isPlaying, pb.progressMs);
    syncQueue(pb.track.uri);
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
    if(canSendSong()){
      waitMs = 0;
    }
    else if(waitMs > EXECUTOR_IDLE_MS){
      waitMs = EXECUTOR_IDLE_MS;
    }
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
    else if(canSendSong()){
      sendSongToSpotify();
    }

    if((int32_t)(millis() - nextSyncMs) >= 0){
      syncNowPlaying();
      nextSyncMs = millis() + SPOTIFY_POLL_MS;
    }
  }
}
