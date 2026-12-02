#include "display_ui.h"
#include "shared_resources.h"
#include "app_types.h"
#include "config.h"
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>

//dari sini full AI (default display oled dari AI, kalo mau ganti ganti aja)
static Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS_PIN, TFT_DC_PIN, TFT_RST_PIN);

static void renderPlayerScreen(const PlayerState &state){
  tft.fillScreen(ST77XX_BLACK);

  // Header bar
  tft.fillRect(0, 0, 160, 18, ST77XX_GREEN);
  tft.setTextColor(ST77XX_BLACK);
  tft.setTextSize(1);
  tft.setCursor(4, 5);
  tft.print("TRACKIFY");
  tft.setCursor(108, 5);
  tft.print(state.isPlaying ? "PLAYING" : "PAUSED");

  // Info lagu aktif
  tft.setTextColor(ST77XX_WHITE);
  tft.setCursor(4, 26);
  tft.print("Now Playing:");

  tft.setTextColor(ST77XX_CYAN);
  tft.setCursor(4, 38);
  tft.print(state.currentTitle);

  tft.setTextColor(ST77XX_YELLOW);
  tft.setCursor(4, 56);
  tft.print(state.currentArtist);

  // Volume bar
  tft.drawFastHLine(0, 76, 160, ST77XX_WHITE);
  tft.setTextColor(ST77XX_WHITE);
  tft.setCursor(4, 82);
  tft.printf("Vol: %d%%", state.volume);
  tft.drawRect(64, 82, 90, 8, ST77XX_WHITE);
  int barWidth = (state.volume * 86) / 100;
  if(barWidth > 0){
    tft.fillRect(66, 84, barWidth, 4, ST77XX_GREEN);
  }

  // Footer mode tombol & antrean
  tft.drawFastHLine(0, 98, 160, ST77XX_WHITE);
  tft.setTextColor(ST77XX_WHITE);
  tft.setCursor(4, 106);
  tft.printf("Mode: %s", getModeName(state.activeMode));
  tft.setCursor(112, 106);
  tft.printf("Q:%u/%d", state.queuedCount, SONG_QUEUE_CAP);
}

void initDisplayUI(){
  pinMode(TFT_BL_PIN, OUTPUT);
  digitalWrite(TFT_BL_PIN, HIGH);

  tft.initR(INITR_BLACKTAB);
  tft.setRotation(1);
  tft.fillScreen(ST77XX_BLACK);
  tft.setTextWrap(false);
}

void displaySetBacklight(bool on){
  digitalWrite(TFT_BL_PIN, on ? HIGH : LOW);
}

void displayShowSleepScreen(){
  if(xSemaphoreTake(mutexDisplay, pdMS_TO_TICKS(200)) == pdTRUE){
    tft.fillScreen(ST77XX_BLACK);
    tft.setTextColor(ST77XX_YELLOW);
    tft.setTextSize(2);
    tft.setCursor(18, 48);
    tft.print("SLEEP MODE");
    tft.setTextSize(1);
    tft.setTextColor(ST77XX_WHITE);
    tft.setCursor(16, 74);
    tft.print("Press idle button again");
    xSemaphoreGive(mutexDisplay);
  }
}
//bates AI (jangan apa-apaiin DisplayTask)

void DisplayTask(void * pvParameters){
  TickType_t prevWakeTime = xTaskGetTickCount();
  const TickType_t interval = pdMS_TO_TICKS(150);
  PlayerState localState;
  bool needRedraw = false;

  while(true){
    needRedraw = false;
    if(xSemaphoreTake(mutexState, pdMS_TO_TICKS(50)) == pdTRUE){
      if(globalPlayerState.stateDirty){
        localState = globalPlayerState;
        globalPlayerState.stateDirty = false;
        needRedraw = true;
      }
      xSemaphoreGive(mutexState);
    }

    if(needRedraw){
      if(xSemaphoreTake(mutexDisplay, pdMS_TO_TICKS(200)) == pdTRUE){
        renderPlayerScreen(localState);
        xSemaphoreGive(mutexDisplay);
      }
    }

    vTaskDelayUntil(&prevWakeTime, interval);
  }
}