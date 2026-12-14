#pragma once
#include <Arduino.h>
#include "config.h"

enum CommandType{
  CMD_PLAY,
  CMD_PAUSE,
  CMD_NEXT,
  CMD_PREV,
  CMD_VOL_UP,
  CMD_VOL_DOWN
};

enum ButtonMode{
  MODE_PLAYBACK,
  MODE_TRACK,
  MODE_VOLUME
};

struct CommandData{
  CommandType type;
  char source[12];
};

struct SongRequest{
  char title[TITLE_MAX_LEN];
  char artist[ARTIST_MAX_LEN];
};

struct PlayerState{
  char currentTitle[TITLE_MAX_LEN];
  char currentArtist[ARTIST_MAX_LEN];
  bool isPlaying;
  uint32_t durationMs;       //0 = belum ada lagu
  uint32_t positionMs;       //posisi lagu saat positionStampMs dicatat
  uint32_t positionStampMs;  //millis() saat positionMs dicatat
  int volume;
  ButtonMode activeMode;
  uint8_t queuedCount;       //lagu dari !play yang belum diputar (belum + sudah dikirim ke Spotify)
  bool wifiConnected;
  bool stateDirty;
};