#include "spotify_client.h"
#include "secrets.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>

static const char *API_BASE = "https://api.spotify.com/v1";
static const char *TOKEN_URL = "https://accounts.spotify.com/api/token";

//Koneksi TLS ke api.spotify.com dipakai ulang (keep-alive)
static WiFiClientSecure apiClient;
static HTTPClient apiHttp;
static char accessToken[SPOTIFY_TOKEN_MAX_LEN] = "";
static uint32_t tokenExpiresAtMs = 0;           //millis() saat token perlu di-refresh lagi
static volatile uint32_t tokenRefreshCount = 0; //bukti auto-refresh saat uji > 1 jam

//Spotify kadang mengirim refresh token baru. Token itu disimpan di NVS supaya tetap dipakai
//setelah restart. Kunci "src" mencatat token secrets.h saat itu: kalau secrets.h diganti,
//token di NVS diabaikan.
static const char *NVS_NAMESPACE = "spotify";
static String refreshToken;

static void loadRefreshToken(){
  refreshToken = SPOTIFY_REFRESH_TOKEN;
  Preferences prefs;
  if(!prefs.begin(NVS_NAMESPACE, true)){
    return; //namespace belum pernah dibuat
  }
  String savedFor = prefs.getString("src", "");
  String saved = prefs.getString("rt", "");
  prefs.end();

  if(saved.length() > 0 && savedFor == SPOTIFY_REFRESH_TOKEN){
    refreshToken = saved;
    Serial.println("[Spotify] Using refresh token saved in NVS");
  }
}

static void saveRefreshToken(const char *token){
  Preferences prefs;
  if(!prefs.begin(NVS_NAMESPACE, false)){
    Serial.println("[Spotify] [WARN] Cannot open NVS, new refresh token kept in RAM only");
    return;
  }
  prefs.putString("src", SPOTIFY_REFRESH_TOKEN);
  prefs.putString("rt", token);
  prefs.end();
  Serial.println("[Spotify] New refresh token saved to NVS");
}

static void clearSavedRefreshToken(){
  Preferences prefs;
  if(prefs.begin(NVS_NAMESPACE, false)){
    prefs.clear();
    prefs.end();
  }
}

static String urlEncode(const char *text){
  String out;
  char hex[4];
  for(const char *p = text; *p; p++){
    char c = *p;
    if(isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.' || c == '~'){
      out += c;
    }
    else{
      snprintf(hex, sizeof(hex), "%%%02X", (uint8_t)c);
      out += hex;
    }
  }
  return out;
}

bool spotifyConnectWiFi(){
  //Tanpa verifikasi sertifikat (cukup untuk proyek kuliah). Diatur sebelum connect supaya
  //tetap berlaku kalau WiFi baru tersambung belakangan (lewat wifiMaintain)
  apiClient.setInsecure();
  apiHttp.setReuse(true);

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.printf("[WiFi] Connecting to %s", WIFI_SSID);

  uint32_t start = millis();
  while(WiFi.status() != WL_CONNECTED && millis() - start < WIFI_CONNECT_TIMEOUT_MS){
    vTaskDelay(pdMS_TO_TICKS(500));
    Serial.print(".");
  }

  if(WiFi.status() != WL_CONNECTED){
    Serial.println("\n[WiFi] Failed to connect, running offline");
    return false;
  }
  Serial.printf("\n[WiFi] Connected, IP: %s\n", WiFi.localIP().toString().c_str());
  return true;
}

bool spotifyIsWiFiConnected(){
  return WiFi.status() == WL_CONNECTED;
}

bool spotifyRefreshAccessToken(){
  if(!spotifyIsWiFiConnected()){
    return false;
  }
  if(refreshToken.length() == 0){
    loadRefreshToken();
  }

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.begin(client, TOKEN_URL);
  http.setTimeout(SPOTIFY_HTTP_TIMEOUT_MS);
  http.setAuthorization(SPOTIFY_CLIENT_ID, SPOTIFY_CLIENT_SECRET);
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");

  int code = http.POST(String("grant_type=refresh_token&refresh_token=") + refreshToken);
  String body = http.getString();
  http.end();

  if(code != 200){
    Serial.printf("[Spotify] Token refresh failed (HTTP %d): %s\n", code, body.c_str());
    //Token dari NVS ditolak (mis. dicabut): kembali ke token secrets.h untuk percobaan berikutnya
    if((code == 400 || code == 401) && refreshToken != SPOTIFY_REFRESH_TOKEN){
      Serial.println("[Spotify] Saved refresh token rejected, falling back to secrets.h token");
      refreshToken = SPOTIFY_REFRESH_TOKEN;
      clearSavedRefreshToken();
    }
    return false;
  }

  JsonDocument doc;
  if(deserializeJson(doc, body) != DeserializationError::Ok || doc["access_token"].isNull()){
    Serial.println("[Spotify] Token response invalid");
    return false;
  }
  snprintf(accessToken, sizeof(accessToken), "%s", doc["access_token"].as<const char*>());

  //Refresh lagi SPOTIFY_TOKEN_MARGIN_S detik sebelum kedaluwarsa (token Spotify berlaku 1 jam)
  uint32_t expiresIn = doc["expires_in"] | 3600;
  uint32_t validS = (expiresIn > SPOTIFY_TOKEN_MARGIN_S * 2) ? expiresIn - SPOTIFY_TOKEN_MARGIN_S : expiresIn / 2;
  tokenExpiresAtMs = millis() + validS * 1000UL;
  tokenRefreshCount++;

  const char *newRefresh = doc["refresh_token"] | "";
  if(newRefresh[0] != '\0' && refreshToken != newRefresh){
    refreshToken = newRefresh;
    saveRefreshToken(newRefresh);
  }

  Serial.printf("[Spotify] Access token OK (expires in %lus)\n", (unsigned long)expiresIn);
  return true;
}

uint32_t spotifyGetTokenRefreshCount(){
  return tokenRefreshCount;
}

static bool tokenNeedsRefresh(){
  return accessToken[0] == '\0' || (int32_t)(millis() - tokenExpiresAtMs) >= 0;
}

static int sendApiRequest(const char *method, const String &path, const String &body, String *response){
  apiHttp.begin(apiClient, String(API_BASE) + path);
  apiHttp.setTimeout(SPOTIFY_HTTP_TIMEOUT_MS);
  apiHttp.addHeader("Authorization", String("Bearer ") + accessToken);
  if(body.length() > 0){
    apiHttp.addHeader("Content-Type", "application/json");
  }
  else if(strcmp(method, "GET") != 0){
    apiHttp.addHeader("Content-Length", "0"); //Spotify menolak PUT/POST tanpa header ini (411)
  }

  int code = apiHttp.sendRequest(method, body);
  if(code == 200 && response != NULL){
    *response = apiHttp.getString();
  }
  else if(code < 200 || code >= 300){
    String err = (code > 0) ? apiHttp.getString() : apiHttp.errorToString(code);
    Serial.printf("[Spotify] %s %s -> HTTP %d %s\n", method, path.c_str(), code, err.c_str());
  }
  apiHttp.end();
  return code;
}

//Kirim request ke Web API, body respons 200 disimpan ke response (jika tidak NULL)
static int apiRequest(const char *method, const String &path, const String &body, String *response){
  if(!spotifyIsWiFiConnected()){
    Serial.println("[Spotify] WiFi not connected");
    return -1;
  }
  if(tokenNeedsRefresh() && !spotifyRefreshAccessToken()){
    return -1;
  }

  int code = sendApiRequest(method, path, body, response);
  if(code == 401){
    //Token ditolak sebelum waktunya (mis. dicabut), refresh lalu coba sekali lagi
    Serial.println("[Spotify] Access token rejected, refreshing and retrying");
    if(spotifyRefreshAccessToken()){
      code = sendApiRequest(method, path, body, response);
    }
  }
  return code;
}

static bool apiCommand(const char *method, const String &path, const String &body = ""){
  int code = apiRequest(method, path, body, NULL);
  return code >= 200 && code < 300;
}

bool spotifyPlay(){
  return apiCommand("PUT", "/me/player/play");
}

bool spotifyAddToQueue(const char *uri){
  return apiCommand("POST", "/me/player/queue?uri=" + urlEncode(uri));
}

bool spotifyPause(){
  return apiCommand("PUT", "/me/player/pause");
}

bool spotifyNext(){
  return apiCommand("POST", "/me/player/next");
}

bool spotifyPrevious(){
  return apiCommand("POST", "/me/player/previous");
}

bool spotifySetVolume(int percent){
  return apiCommand("PUT", String("/me/player/volume?volume_percent=") + percent);
}

//Filter JSON agar hanya field lagu yang dipakai yang disimpan di RAM
static void addTrackFilter(JsonObject f){
  f["uri"] = true;
  f["name"] = true;
  f["duration_ms"] = true;
  f["artists"][0]["name"] = true;
  f["album"]["images"][0]["url"] = true;
  f["album"]["images"][0]["width"] = true;
}

static void parseTrack(JsonObjectConst item, SpotifyTrack &out){
  snprintf(out.uri, sizeof(out.uri), "%s", item["uri"] | "");
  snprintf(out.title, sizeof(out.title), "%s", item["name"] | "Unknown Title");
  snprintf(out.artist, sizeof(out.artist), "%s", item["artists"][0]["name"] | "Unknown Artist");
  out.durationMs = item["duration_ms"] | 0;

  //Ambil cover terkecil yang muat di layar (Spotify biasanya punya 64x64)
  out.coverUrl[0] = '\0';
  int bestWidth = COVER_MAX_PX + 1;
  for(JsonObjectConst img : item["album"]["images"].as<JsonArrayConst>()){
    int width = img["width"] | 0;
    if(width > 0 && width < bestWidth){
      bestWidth = width;
      snprintf(out.coverUrl, sizeof(out.coverUrl), "%s", img["url"] | "");
    }
  }
}

SearchResult spotifySearchTrack(const char *title, const char *artist, SpotifyTrack &out){
  String query = title;
  if(artist[0] != '\0' && strcmp(artist, "Unknown Artist") != 0){
    query += " ";
    query += artist;
  }

  String response;
  //Tanpa market=from_token karena butuh scope user-read-private (403), negara akun tetap dipakai otomatis
  String path = "/search?type=track&limit=1&q=" + urlEncode(query.c_str());
  int code = apiRequest("GET", path, "", &response);
  if(code == 400 || code == 404){
    return SEARCH_NOT_FOUND;
  }
  if(code != 200){
    return SEARCH_ERROR;
  }

  JsonDocument filter;
  addTrackFilter(filter["tracks"]["items"][0].to<JsonObject>());
  JsonDocument doc;
  if(deserializeJson(doc, response, DeserializationOption::Filter(filter)) != DeserializationError::Ok){
    Serial.println("[Spotify] Search JSON parse error");
    return SEARCH_ERROR;
  }

  JsonObjectConst item = doc["tracks"]["items"][0];
  if(item.isNull()){
    return SEARCH_NOT_FOUND;
  }
  parseTrack(item, out);
  return (out.uri[0] != '\0') ? SEARCH_FOUND : SEARCH_NOT_FOUND;
}

bool spotifyGetPlayback(SpotifyPlayback &out){
  memset(&out, 0, sizeof(out));
  out.volume = -1;

  String response;
  int code = apiRequest("GET", "/me/player?market=from_token", "", &response);
  if(code == 204){
    return true; //tidak ada sesi Spotify aktif
  }
  if(code != 200){
    return false;
  }

  JsonDocument filter;
  filter["is_playing"] = true;
  filter["progress_ms"] = true;
  filter["device"]["volume_percent"] = true;
  addTrackFilter(filter["item"].to<JsonObject>());

  JsonDocument doc;
  if(deserializeJson(doc, response, DeserializationOption::Filter(filter)) != DeserializationError::Ok){
    Serial.println("[Spotify] Player JSON parse error");
    return false;
  }

  out.active = true;
  out.isPlaying = doc["is_playing"] | false;
  out.progressMs = doc["progress_ms"] | 0;
  out.volume = doc["device"]["volume_percent"] | -1;

  JsonObjectConst item = doc["item"];
  if(!item.isNull()){
    out.hasTrack = true;
    parseTrack(item, out.track);
  }
  return true;
}

bool spotifyFindInQueue(const char uris[][SPOTIFY_URI_MAX_LEN], size_t count, bool *found){
  for(size_t i = 0; i < count; i++){
    found[i] = false;
  }
  if(!spotifyIsWiFiConnected() || (tokenNeedsRefresh() && !spotifyRefreshAccessToken())){
    return false;
  }

  //Respons berisi sampai 20 lagu lengkap, jadi di-parse langsung dari stream agar hemat RAM
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.useHTTP10(true);
  http.begin(client, String(API_BASE) + "/me/player/queue");
  http.setTimeout(SPOTIFY_HTTP_TIMEOUT_MS);
  http.addHeader("Authorization", String("Bearer ") + accessToken);

  int code = http.GET();
  if(code != 200){
    Serial.printf("[Spotify] GET /me/player/queue -> HTTP %d\n", code);
    http.end();
    return false;
  }

  JsonDocument filter;
  filter["queue"][0]["uri"] = true;
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if(err != DeserializationError::Ok || !doc["queue"].is<JsonArray>()){
    Serial.printf("[Spotify] Queue JSON parse error: %s\n", err.c_str());
    return false;
  }

  //Satu item antrean hanya mencocokkan satu entri, supaya lagu yang sama bisa diantre dua kali
  for(JsonObjectConst item : doc["queue"].as<JsonArrayConst>()){
    const char *uri = item["uri"] | "";
    for(size_t i = 0; i < count; i++){
      if(!found[i] && strcmp(uris[i], uri) == 0){
        found[i] = true;
        break;
      }
    }
  }
  return true;
}

bool spotifyDownloadCover(const char *url, uint8_t *buf, size_t maxLen, size_t &outLen){
  outLen = 0;
  if(!spotifyIsWiFiConnected()){
    return false;
  }

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.useHTTP10(true); //hindari chunked encoding agar bisa dibaca langsung dari stream
  http.begin(client, url);
  http.setTimeout(SPOTIFY_HTTP_TIMEOUT_MS);

  int code = http.GET();
  int size = http.getSize();
  bool ok = false;
  if(code == 200 && size > 0 && (size_t)size <= maxLen){
    outLen = http.getStream().readBytes(buf, size);
    ok = (outLen == (size_t)size);
  }
  else{
    Serial.printf("[Spotify] Cover download failed (HTTP %d, %d bytes)\n", code, size);
  }
  http.end();
  return ok;
}
