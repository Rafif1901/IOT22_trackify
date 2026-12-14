#pragma once
#include <Arduino.h>

//Serial
#define SERIAL_BAUD 115200

//Push Button
#define BTN_ACT1_PIN 32
#define BTN_ACT2_PIN 33
#define BTN_MODE_PIN 25
#define BTN_SLEEP_PIN 26

//Buzzer
#define BUZZER_PIN 27

//TFT 1.77 (Oled)
#define TFT_CS_PIN 5
#define TFT_DC_PIN 16
#define TFT_RST_PIN 4
#define TFT_BL_PIN 17

//System and Capacity
#define CMD_QUEUE_CAP 10
#define SONG_QUEUE_CAP 10
#define TITLE_MAX_LEN 40
#define ARTIST_MAX_LEN 32

//Timing
#define DEBOUNCE_MS 50
#define MODE_HOLD_MS 1000
#define BUZZER_PULSE_MS 100

//Audio dummy
#define VOL_DEFAULT 50
#define VOL_STEP 10
#define VOL_MIN 0
#define VOL_MAX 100

//Durasi lagu dummy (3:20) sampai ada data dari Spotify
#define SONG_DUMMY_DURATION_MS 200000UL

//WiFi & Spotify (Fase 5)
#define WIFI_CONNECT_TIMEOUT_MS 15000
#define SPOTIFY_HTTP_TIMEOUT_MS 5000
#define SPOTIFY_POLL_MS 3000          //interval sinkron Now Playing
#define SPOTIFY_POST_CMD_POLL_MS 1000 //sinkron ulang setelah perintah
#define QUEUE_RETRY_MS 10000          //jeda coba lagi kalau lagu gagal dikirim ke antrean Spotify
#define QUEUE_CHECK_MS 30000          //interval mencocokkan angka Q dengan antrean Spotify
#define QUEUE_SETTLE_MS 5000          //lagu yang baru dikirim belum tentu langsung muncul di antrean Spotify
#define EXECUTOR_IDLE_MS 500          //paling lama menunggu sebelum mengecek song_queue
#define SPOTIFY_TOKEN_MAX_LEN 400
#define SPOTIFY_TOKEN_MARGIN_S 60     //refresh access token 60 detik sebelum kedaluwarsa
#define SPOTIFY_URI_MAX_LEN 64
#define COVER_URL_MAX_LEN 128
#define COVER_MAX_PX 64
#define COVER_MAX_BYTES 8192

//Stabilisasi & monitoring (Fase 7)
#define HEALTH_TICK_MS 1000           //HealthTask bangun tiap 1 detik
#define HEALTH_REPORT_MS 60000        //laporan kesehatan ke Serial tiap 1 menit
#define HEALTH_FIRST_REPORT_MS 10000  //laporan pertama 10 detik setelah boot
#define HEALTH_STACK_WARN_BYTES 512   //peringatan kalau sisa stack task < ini
#define HEALTH_HEAP_WARN_BYTES 20000  //peringatan kalau heap bebas < ini (TLS butuh sekitar 40 KB)
#define HEALTH_MAX_TASKS 8
#define HEALTH_STACK_BYTES 3072
#define WIFI_RECOVER_MS 20000         //masih putus selama ini -> WiFi.begin() ulang
