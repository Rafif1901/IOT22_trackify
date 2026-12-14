#pragma once
#include <Arduino.h>
#include "config.h"

struct SpotifyTrack{
  char uri[SPOTIFY_URI_MAX_LEN];
  char title[TITLE_MAX_LEN];
  char artist[ARTIST_MAX_LEN];
  uint32_t durationMs;
  char coverUrl[COVER_URL_MAX_LEN]; //kosong jika tidak ada cover <= COVER_MAX_PX
};

struct SpotifyPlayback{
  bool active;      //false jika tidak ada perangkat/lagu aktif (HTTP 204)
  bool isPlaying;
  int volume;       //-1 jika perangkat tidak mendukung volume
  uint32_t progressMs;
  bool hasTrack;
  SpotifyTrack track;
};

enum SearchResult{
  SEARCH_FOUND,
  SEARCH_NOT_FOUND, //tidak ada hasil, percuma dicoba lagi
  SEARCH_ERROR      //gangguan jaringan/API, boleh dicoba lagi
};

//Selain spotifyConnectWiFi(), hanya dipanggil dari CommandExecutorTask
bool spotifyConnectWiFi();
bool spotifyIsWiFiConnected();
bool spotifyRefreshAccessToken();
uint32_t spotifyGetTokenRefreshCount(); //berapa kali access token berhasil di-refresh

bool spotifyPlay();
bool spotifyAddToQueue(const char *uri);
bool spotifyPause();
bool spotifyNext();
bool spotifyPrevious();
bool spotifySetVolume(int percent);

SearchResult spotifySearchTrack(const char *title, const char *artist, SpotifyTrack &out);
bool spotifyGetPlayback(SpotifyPlayback &out);
//found[i] = true kalau uris[i] masih ada di antrean Spotify
bool spotifyFindInQueue(const char uris[][SPOTIFY_URI_MAX_LEN], size_t count, bool *found);
bool spotifyDownloadCover(const char *url, uint8_t *buf, size_t maxLen, size_t &outLen);
