#include "display_ui.h"
#include "shared_resources.h"
#include "app_types.h"
#include "config.h"
#include <SPI.h>
#include <string.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <TJpg_Decoder.h>

static Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS_PIN, TFT_DC_PIN, TFT_RST_PIN);

//Warna (RGB565)
static constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b){
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}
static const uint16_t COL_BG = rgb(0, 0, 0);
static const uint16_t COL_TEXT = rgb(255, 255, 255);
static const uint16_t COL_MUTED = rgb(170, 170, 170);
static const uint16_t COL_TRACK = rgb(64, 64, 64);
static const uint16_t COL_GREEN = rgb(30, 215, 96);
static const uint16_t COL_BLUE = rgb(80, 170, 255);
static const uint16_t COL_ORANGE = rgb(255, 160, 40);

//Layout 160x128 (font default 6x8 px per huruf)
static const int CHAR_W = 6;
static const int HEADER_Y = 4;
static const int COVER_X = 4;
static const int COVER_Y = 17;
static const int COVER_SIZE = 64;
static const int INFO_X = 74;
static const int INFO_CHARS = 14;
static const int TITLE_Y = 19;
static const int ARTIST_Y = 43;
static const int VOL_Y = 60;
static const int VOL_BAR_Y = 72;
static const int BAR_X = 4;
static const int BAR_W = 152;
static const int PROGRESS_Y = 87;
static const int TIME_Y = 95;
static const int FOOTER_Y = 108;
static const int FOOTER_W = 74;
static const int FOOTER_H = 18;
static const int FOOTER_RIGHT_X = 82;

//Yang terakhir tergambar di layar, dilindungi mutexDisplay
static PlayerState drawn;
static int drawnBarWidth = -1;
static uint32_t drawnSecond = 0;
static bool needFullRedraw = true;
static volatile bool screenAsleep = false;

//Cover JPEG dari Spotify, dilindungi mutexDisplay
static uint8_t coverJpg[COVER_MAX_BYTES];
static size_t coverLen = 0;
static bool coverChanged = false;

static void printAt(int x, int y, const char *text, uint16_t color, uint16_t bg = COL_BG){
  tft.setTextSize(1);
  tft.setTextColor(color, bg);
  tft.setCursor(x, y);
  tft.print(text);
}

//Cetak maksimal INFO_CHARS huruf, sisa kolom diisi spasi untuk menimpa teks lama
static void printInfoLine(int y, const char *text, size_t len, uint16_t color){
  char line[INFO_CHARS + 1];
  if(len > (size_t)INFO_CHARS){
    snprintf(line, sizeof(line), "%.*s...", INFO_CHARS - 3, text);
  }
  else{
    snprintf(line, sizeof(line), "%-*.*s", INFO_CHARS, (int)len, text);
  }
  printAt(INFO_X, y, line, color);
}

static void drawTitle(const char *title){
  size_t len = strlen(title);
  size_t firstLen = len;
  size_t secondStart = len;

  if(len > (size_t)INFO_CHARS){
    //Pecah di spasi terakhir yang masih muat, kalau tidak ada potong di batas kolom
    firstLen = INFO_CHARS;
    secondStart = INFO_CHARS;
    for(int i = INFO_CHARS; i > 0; i--){
      if(title[i] == ' '){
        firstLen = i;
        secondStart = i + 1;
        break;
      }
    }
  }
  printInfoLine(TITLE_Y, title, firstLen, COL_TEXT);
  printInfoLine(TITLE_Y + 10, title + secondStart, len - secondStart, COL_TEXT);
}

static void drawStatus(bool isPlaying){
  uint16_t color = isPlaying ? COL_GREEN : COL_MUTED;
  tft.fillRect(4, HEADER_Y, 8, 8, COL_BG);
  if(isPlaying){
    tft.fillTriangle(4, HEADER_Y, 4, HEADER_Y + 6, 10, HEADER_Y + 3, color);
  }
  else{
    tft.fillRect(4, HEADER_Y, 2, 7, color);
    tft.fillRect(8, HEADER_Y, 2, 7, color);
  }
  printAt(15, HEADER_Y, isPlaying ? "PLAYING" : "PAUSED ", color);
}

static void drawQueueCount(uint8_t count){
  char text[12];
  char padded[12];
  snprintf(text, sizeof(text), "Q:%u/%d", count, SONG_QUEUE_CAP);
  snprintf(padded, sizeof(padded), "%7s", text);
  printAt(156 - 7 * CHAR_W, HEADER_Y, padded, COL_MUTED);
}

static bool coverOutput(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t *bitmap){
  tft.drawRGBBitmap(x, y, bitmap, w, h);
  return true;
}

static void drawCoverPlaceholder(){
  tft.fillRect(COVER_X, COVER_Y, COVER_SIZE, COVER_SIZE, COL_TRACK);
  tft.fillCircle(COVER_X + 23, COVER_Y + 44, 6, COL_MUTED);
  tft.fillCircle(COVER_X + 41, COVER_Y + 40, 6, COL_MUTED);
  tft.fillRect(COVER_X + 27, COVER_Y + 18, 3, 26, COL_MUTED);
  tft.fillRect(COVER_X + 45, COVER_Y + 14, 3, 26, COL_MUTED);
  tft.fillTriangle(COVER_X + 27, COVER_Y + 18, COVER_X + 47, COVER_Y + 14, COVER_X + 47, COVER_Y + 20, COL_MUTED);
  tft.fillTriangle(COVER_X + 27, COVER_Y + 18, COVER_X + 27, COVER_Y + 24, COVER_X + 47, COVER_Y + 20, COL_MUTED);
}

//JPEG maksimal 64x64, jika kosong/gagal decode pakai placeholder
static void drawCover(){
  if(coverLen == 0 || TJpgDec.drawJpg(COVER_X, COVER_Y, coverJpg, coverLen) != JDR_OK){
    drawCoverPlaceholder();
  }
}

static void drawVolume(int volume){
  char text[12];
  snprintf(text, sizeof(text), "Vol %d%%", volume);
  printInfoLine(VOL_Y, text, strlen(text), COL_MUTED);

  int width = INFO_CHARS * CHAR_W - 2;
  int filled = (volume * width) / VOL_MAX;
  tft.fillRect(INFO_X, VOL_BAR_Y, filled, 3, COL_TEXT);
  tft.fillRect(INFO_X + filled, VOL_BAR_Y, width - filled, 3, COL_TRACK);
}

static void drawProgressBar(int filled){
  tft.fillRect(BAR_X, PROGRESS_Y, filled, 4, COL_GREEN);
  tft.fillRect(BAR_X + filled, PROGRESS_Y, BAR_W - filled, 4, COL_TRACK);
}

static void drawTime(int x, uint32_t totalSeconds, bool alignRight){
  char text[16];
  char padded[16];
  snprintf(text, sizeof(text), "%lu:%02lu",
    (unsigned long)(totalSeconds / 60), (unsigned long)(totalSeconds % 60));
  snprintf(padded, sizeof(padded), alignRight ? "%6s" : "%-6s", text);
  printAt(x, TIME_Y, padded, COL_MUTED);
}

//Segitiga 7x7 px, menghadap kanan atau kiri
static void drawArrow(int x, int y, bool toRight){
  if(toRight){
    tft.fillTriangle(x, y, x, y + 6, x + 5, y + 3, COL_BG);
  }
  else{
    tft.fillTriangle(x + 5, y, x + 5, y + 6, x, y + 3, COL_BG);
  }
}

static void drawFooter(ButtonMode mode){
  const int iconLeftX = BAR_X + 14;
  const int iconRightX = FOOTER_RIGHT_X + 14;
  const int iconY = FOOTER_Y + 6;
  const char *left = "Play";
  const char *right = "Pause";
  uint16_t color = COL_GREEN;

  if(mode == MODE_TRACK){
    left = "Next";
    right = "Prev";
    color = COL_BLUE;
  }
  else if(mode == MODE_VOLUME){
    left = "Vol +";
    right = "Vol -";
    color = COL_ORANGE;
  }

  tft.fillRoundRect(BAR_X, FOOTER_Y, FOOTER_W, FOOTER_H, 4, color);
  tft.fillRoundRect(FOOTER_RIGHT_X, FOOTER_Y, FOOTER_W, FOOTER_H, 4, color);

  int textOffset = 30;
  if(mode == MODE_PLAYBACK){
    drawArrow(iconLeftX, iconY, true);
    tft.fillRect(iconRightX, iconY, 2, 7, COL_BG);
    tft.fillRect(iconRightX + 4, iconY, 2, 7, COL_BG);
  }
  else if(mode == MODE_TRACK){
    drawArrow(iconLeftX, iconY, true);
    drawArrow(iconLeftX + 6, iconY, true);
    drawArrow(iconRightX, iconY, false);
    drawArrow(iconRightX + 6, iconY, false);
  }
  else{
    textOffset = (FOOTER_W - 5 * CHAR_W) / 2;
  }
  printAt(BAR_X + textOffset, iconY, left, COL_BG, color);
  printAt(FOOTER_RIGHT_X + textOffset, iconY, right, COL_BG, color);
}

//Hanya menggambar bagian yang berbeda dari isi layar terakhir (anti-flicker)
static void renderPlayerScreen(const PlayerState &state){
  bool full = needFullRedraw;
  if(full){
    tft.fillScreen(COL_BG);
  }

  if(full || state.isPlaying != drawn.isPlaying){
    drawStatus(state.isPlaying);
  }
  if(full || state.queuedCount != drawn.queuedCount){
    drawQueueCount(state.queuedCount);
  }

  bool songChanged = strcmp(state.currentTitle, drawn.currentTitle) != 0
    || strcmp(state.currentArtist, drawn.currentArtist) != 0;
  if(full || songChanged || coverChanged){
    drawCover();
    coverChanged = false;
  }
  if(full || songChanged){
    drawTitle(state.currentTitle);
    printInfoLine(ARTIST_Y, state.currentArtist, strlen(state.currentArtist), COL_MUTED);
  }
  if(full || state.volume != drawn.volume){
    drawVolume(state.volume);
  }

  uint32_t position = getPlaybackPositionMs(state);
  int barWidth = 0;
  if(state.durationMs > 0){
    barWidth = (int)((uint64_t)position * BAR_W / state.durationMs);
  }
  if(full || barWidth != drawnBarWidth){
    drawProgressBar(barWidth);
    drawnBarWidth = barWidth;
  }
  if(full || position / 1000 != drawnSecond){
    drawTime(BAR_X, position / 1000, false);
    drawnSecond = position / 1000;
  }
  if(full || state.durationMs != drawn.durationMs){
    drawTime(156 - 6 * CHAR_W, state.durationMs / 1000, true);
  }
  if(full || state.activeMode != drawn.activeMode){
    drawFooter(state.activeMode);
  }

  drawn = state;
  needFullRedraw = false;
}

void initDisplayUI(){
  pinMode(TFT_BL_PIN, OUTPUT);
  digitalWrite(TFT_BL_PIN, HIGH);

  tft.initR(INITR_BLACKTAB);
  tft.setRotation(1);
  tft.fillScreen(COL_BG);
  tft.setTextWrap(false);

  TJpgDec.setJpgScale(1);
  TJpgDec.setCallback(coverOutput);
}

void displaySetBacklight(bool on){
  digitalWrite(TFT_BL_PIN, on ? HIGH : LOW);
  if(on){
    screenAsleep = false;
  }
}

void displaySetCover(const uint8_t *jpg, size_t len){
  if(xSemaphoreTake(mutexDisplay, pdMS_TO_TICKS(500)) == pdTRUE){
    coverLen = (jpg != NULL && len <= sizeof(coverJpg)) ? len : 0;
    if(coverLen > 0){
      memcpy(coverJpg, jpg, coverLen);
    }
    coverChanged = true;
    xSemaphoreGive(mutexDisplay);
  }
}

void displayShowSleepScreen(){
  //Tahan DisplayTask supaya layar sleep tidak tertimpa sampai backlight nyala lagi
  screenAsleep = true;
  if(xSemaphoreTake(mutexDisplay, pdMS_TO_TICKS(200)) == pdTRUE){
    needFullRedraw = true;
    tft.fillScreen(COL_BG);
    tft.setTextColor(COL_ORANGE);
    tft.setTextSize(2);
    tft.setCursor(20, 48);
    tft.print("SLEEP MODE");
    printAt(11, 74, "Press idle button again", COL_TEXT);
    xSemaphoreGive(mutexDisplay);
  }
}

void DisplayTask(void * pvParameters){
  TickType_t prevWakeTime = xTaskGetTickCount();
  const TickType_t interval = pdMS_TO_TICKS(150);
  PlayerState localState;
  bool hasState = false;

  while(true){
    if(xSemaphoreTake(mutexState, pdMS_TO_TICKS(50)) == pdTRUE){
      if(globalPlayerState.stateDirty){
        localState = globalPlayerState;
        globalPlayerState.stateDirty = false;
        hasState = true;
      }
      xSemaphoreGive(mutexState);
    }

    //Dipanggil tiap interval karena progress bar tetap berjalan tanpa ada perintah baru
    if(hasState && xSemaphoreTake(mutexDisplay, pdMS_TO_TICKS(200)) == pdTRUE){
      if(!screenAsleep){
        renderPlayerScreen(localState);
      }
      xSemaphoreGive(mutexDisplay);
    }

    vTaskDelayUntil(&prevWakeTime, interval);
  }
}
