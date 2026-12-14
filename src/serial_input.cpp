#include "serial_input.h"
#include "shared_resources.h"
#include "buzzer_feedback.h"
#include "system_monitor.h"
#include "app_types.h"
#include "config.h"

static void sendSerialCommand(CommandType type){
  CommandData cmd;
  cmd.type = type;
  snprintf(cmd.source, sizeof(cmd.source), "Serial");
  if(xQueueSend(command_queue, &cmd, 0) != pdPASS){
    Serial.println("[InputSerialTask] Command queue full!");
  }
}

static void handlePlaySongCommand(String payload){
  payload.trim();
  if(payload.length() == 0){
    Serial.println("[InputSerialTask] Format: !play <Song Title> | <Artist Name (optional)>");
    return;
  }

  String titleStr = "";
  String artistStr = "Unknown Artist";
  int sepIndex = payload.indexOf('|');

  if(sepIndex != -1){
    titleStr = payload.substring(0, sepIndex);
    artistStr = payload.substring(sepIndex + 1);
    titleStr.trim();
    artistStr.trim();
    if(artistStr.length() == 0){
      artistStr = "Unknown Artist";
    }
  }
  else{
    titleStr = payload;
  }

  if(titleStr.length() == 0){
    Serial.println("[InputSerialTask] Song title cant be empty.");
    return;
  }

  SongRequest req;
  snprintf(req.title, TITLE_MAX_LEN, "%s", titleStr.c_str());
  snprintf(req.artist, ARTIST_MAX_LEN, "%s", artistStr.c_str());

  //queuedCount diubah bersama song_queue di dalam mutexState supaya angkanya selalu cocok.
  //Batas 10 juga menghitung lagu yang sudah masuk antrean Spotify tapi belum diputar
  uint8_t currentCount = 0;
  bool added = false;
  if(xSemaphoreTake(mutexState, portMAX_DELAY) == pdTRUE){
    if(globalPlayerState.queuedCount < SONG_QUEUE_CAP && xQueueSend(song_queue, &req, 0) == pdPASS){
      globalPlayerState.queuedCount++;
      globalPlayerState.stateDirty = true;
      added = true;
    }
    currentCount = globalPlayerState.queuedCount;
    xSemaphoreGive(mutexState);
  }

  if(added){
    Serial.printf("[%lu] InputSerialTask : Song added to queue (%u/%d) -> %s | %s\n",
      xTaskGetTickCount(), currentCount, SONG_QUEUE_CAP, req.title, req.artist);
  }
  else{
    Serial.printf("[%lu] InputSerialTask : [WARN] Song queue is full (maxx %d)! Song rejected: %s\n",
      xTaskGetTickCount(), SONG_QUEUE_CAP, req.title);
    buzzerBeep(2);
  }
}

void InputSerialTask(void * pvParameters){
  TickType_t prevWakeTime = xTaskGetTickCount();
  const TickType_t interval = pdMS_TO_TICKS(100);

  Serial.println("[InputSerialTask] Commands: play | pause | next | prev | vol+ | vol- | !play <Song Title> | <Artist Name> | health");

  while(true){
    if(Serial.available()){
      String line = Serial.readStringUntil('\n');
      line.trim();

      if(line.length() > 0){
        String lowerLine = line;
        lowerLine.toLowerCase();

        if(lowerLine == "play"){
          sendSerialCommand(CMD_PLAY);
        }
        else if(lowerLine == "pause"){
          sendSerialCommand(CMD_PAUSE);
        }
        else if(lowerLine == "next"){
          sendSerialCommand(CMD_NEXT);
        }
        else if(lowerLine == "prev" || lowerLine == "rewind"){
          sendSerialCommand(CMD_PREV);
        }
        else if(lowerLine == "vol+" || lowerLine == "volup"){
          sendSerialCommand(CMD_VOL_UP);
        }
        else if(lowerLine == "vol-" || lowerLine == "voldown"){
          sendSerialCommand(CMD_VOL_DOWN);
        }
        else if(lowerLine == "health"){
          systemMonitorRequestReport(); //Fase 7: laporan kesehatan saat itu juga
        }
        else if(lowerLine.startsWith("!play ")){
          String payload = line.substring(6);
          handlePlaySongCommand(payload);
        }
        else{
          Serial.printf("[InputSerialTask] Unknown command : '%s'\n", line.c_str());
        }
      }
    }
    vTaskDelayUntil(&prevWakeTime, interval);
  }
}