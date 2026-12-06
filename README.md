---
title: Trackify — Spesifikasi Arsitektur & Program Lengkap (Fase 0 – Fase 7)
tags: IoT, ESP32, FreeRTOS, PlatformIO, Spotify-API, MQTT, Node-RED, Blynk
---

# Trackify: ESP32 IoT Spotify Remote Controller (Spec Fase 0 – Fase 7)

> **Tujuan Dokumen:** Dokumen ini berisi spesifikasi lengkap arsitektur perangkat lunak, daftar fitur, alur kerja FreeRTOS, serta rincian isi setiap file program proyek **Trackify** dari **Fase 0 hingga Fase 7**. Dokumen ini disusun murni sebagai perantara ide dan konteks teknis (*handoff specification*) agar anggota tim lain dapat memahami keseluruhan sistem dan menggunakannya sebagai acuan lanjutan.

---

## 1. Ringkasan Konsep & Lingkup Proyek

**Trackify** adalah perangkat *IoT Spotify Remote Controller & Now-Playing Tracker* berbasis **ESP32 DevKit** menggunakan framework **Arduino (PlatformIO)** dan **FreeRTOS**.

* **Konsep Utama (Opsi B — Remote Controller + Audio Feedback):**
  * Perangkat berfungsi sebagai remote pengendali pemutaran musik Spotify melalui **Spotify Web API (HTTPS + JSON)**. Audio musik tetap diputar dari perangkat utama pengguna (HP/laptop) yang memiliki sesi Spotify aktif.
  * Perangkat tidak menyimpan file MP3 lokal, melainkan dilengkapi **buzzer** khusus untuk *audio feedback* (notifikasi pergantian mode, bangun dari sleep, dan peringatan antrean penuh) serta layar **TFT 1.77" (`160x128`)** untuk menampilkan informasi lagu aktif, volume, mode tombol, dan status antrean.
* **Arsitektur Decoupled (Terpisah via Queue):**
  * Seluruh sumber input (Serial Monitor, Push Button, dan Dashboard MQTT) dipisahkan dari eksekutor perintah melalui **FreeRTOS Queue**. Hal ini memastikan modul lokal (Fase 0 – 4) dan modul jaringan (Fase 5 – 7) dapat dikembangkan secara modular tanpa saling merusak.
* **Pemetaan Materi Mata Kuliah IoT:**
  * **Modul 2 (Task Management):** Multi-tasking dan pembagian beban dual-core ESP32 (`Core 0` & `Core 1`).
  * **Modul 3 (Memory Management & Queue):** Pengiriman `struct` statis (`char[]`, tanpa `String`) via `command_queue` dan `song_queue`.
  * **Modul 4 (Deadlock & Synchronization):** Proteksi *shared state* dan bus SPI layar menggunakan Mutex (`mutexState`, `mutexDisplay`).
  * **Modul 5 (Software Timer):** One-Shot Timer untuk deteksi *long-press* mode tombol (`1000 ms`) dan durasi bunyi buzzer *non-blocking* (`100 ms`).
  * **Modul 7 (WiFi, HTTP, MQTT):** Koneksi WiFi, autentikasi Spotify OAuth2, request HTTPS/JSON ke Spotify Web API, serta komunikasi MQTT Broker.
  * **Modul 8 (Power Management):** Implementasi **Light Sleep** dengan *GPIO wake-up* agar isi RAM dan antrean lagu tetap utuh.
  * **Modul 9 (IoT Platform):** Integrasi dashboard **Node-RED / Blynk** untuk menampilkan *Now Playing* dan kontrol jarak jauh.
  * *(Catatan: Modul 6 Bluetooth/BLE sengaja tidak digunakan untuk menghindari overhead RAM/Flash saat berjalan bersamaan dengan WiFi + TLS).*

---

## 2. Roadmap Pengembangan (Fase 0 – Fase 7)

| Fase | Fokus Utama | Status Jaringan | Modul Terkait |
| :--- | :--- | :---: | :--- |
| **Fase 0** | Struktur PlatformIO, `struct`/`enum`, Queue, Mutex, & *Dummy Command Executor* | Offline | Modul 2, 3, 4 |
| **Fase 1** | `InputSerialTask`, parser command general + `!play`, & `song_queue` (maks 10 lagu) | Offline | Modul 2, 3 |
| **Fase 2** | Multiplexing 3 Push Button, debouncing, One-Shot Timer *long-press*, & Buzzer | Offline | Modul 2, 5 |
| **Fase 3** | Driver & UI layar TFT `1.77" 160x128` + proteksi `mutexState` & `mutexDisplay` | Offline | Modul 2, 4 |
| **Fase 4** | Power Management: tombol idle untuk **Light Sleep** & *GPIO wake-up* | Offline | Modul 5, 8 |
| **Fase 5** | Koneksi WiFi, Spotify OAuth2 (Refresh Token), & eksekusi perintah via HTTPS + JSON | **Online** | Modul 7 |
| **Fase 6** | Integrasi MQTT Broker & Dashboard **Node-RED / Blynk** (*Now Playing* & remote) | **Online** | Modul 7, 9 |
| **Fase 7** | Integrasi penuh, *auto-reconnect* WiFi pasca-sleep, *auto-refresh* token, monitoring kesehatan sistem, & uji stabilitas | **Online** | Semua Modul |

---

## 3. Daftar Fitur Lengkap (Fase 0 – Fase 7)

### A. 6 Instruksi Kontrol Utama (Fase 0)
Seluruh sumber input (Serial Monitor, Push Button, dan Dashboard MQTT) menghasilkan paket `CommandData` untuk 6 instruksi standar:
1. `CMD_PLAY` — Memutar/melanjutkan lagu (atau mengambil lagu pertama dari `song_queue` jika belum ada lagu aktif).
2. `CMD_PAUSE` — Menjeda pemutaran lagu.
3. `CMD_NEXT` — Berpindah ke lagu berikutnya (prioritas mengambil dari `song_queue` lokal jika ada, atau skip track Spotify).
4. `CMD_PREV` — Mengulang (*rewind*) atau kembali ke lagu sebelumnya.
5. `CMD_VOL_UP` — Menaikkan volume sebesar `10%` (maks `100%`).
6. `CMD_VOL_DOWN` — Menurunkan volume sebesar `10%` (min `0%`).

### B. Input Serial & Antrean 10 Lagu (Fase 1)
* Menerima perintah teks via Serial Monitor (`115200` baud): `play`, `pause`, `next`, `prev`/`rewind`, `vol+`/`volup`, `vol-`/`voldown` (*case-insensitive*).
* Menerima permintaan tambah lagu dengan format:
  * `!play <judul lagu> | <nama artis>`
  * `!play <judul lagu>` *(nama artis opsional; default `"Unknown Artist"`)*
* **Kapasitas Maksimal 10 Lagu:** Disimpan pada `song_queue`. Jika antrean sudah penuh (`10/10`), pengiriman *non-blocking* (`0` tick) langsung menolak lagu ke-11, mencetak log `[WARN]` di Serial Monitor, dan memicu **2x beep buzzer**.

### C. Multiplexing Push Button & Mode Selector (Fase 2)
* Menghemat jumlah tombol fisik dengan skema **2 tombol aksi (`BTN_ACT1`, `BTN_ACT2`) + 1 tombol mode (`BTN_MODE`)**.
* Menahan `BTN_MODE` selama `1000 ms` memicu **One-Shot Software Timer** untuk memutar mode secara siklis disertai **1x beep buzzer**:
  `MODE_PLAYBACK` $\rightarrow$ `MODE_TRACK` $\rightarrow$ `MODE_VOLUME` $\rightarrow$ `MODE_PLAYBACK`
* Jika `BTN_MODE` dilepas sebelum `1000 ms`, timer dibatalkan dan mode tidak berubah.

| Mode Aktif | Fungsi `BTN_ACT1` | Fungsi `BTN_ACT2` |
| :--- | :--- | :--- |
| **`MODE_PLAYBACK`** | `CMD_PLAY` | `CMD_PAUSE` |
| **`MODE_TRACK`** | `CMD_NEXT` | `CMD_PREV` |
| **`MODE_VOLUME`** | `CMD_VOL_UP` | `CMD_VOL_DOWN` |

### D. Audio Feedback Non-Blocking (Fase 2)
* Menggunakan **One-Shot Software Timer** (`100 ms`) sehingga bunyi buzzer tidak memblokir eksekusi task FreeRTOS lain.
* Pola notifikasi: **1x Beep** (ganti mode / wake-up dari sleep) dan **2x Beep** (`song_queue` penuh / error jaringan).

### E. Antarmuka Layar TFT `1.77" 160x128` (Fase 3)
* Orientasi lanskap (`160x128`) menampilkan: Header (`TRACKIFY` + status `PLAYING`/`PAUSED`), judul lagu & artis aktif, persentase & *progress bar* volume, serta footer mode tombol aktif + sisa antrean (`Q: X/10`).
* Menggunakan mekanisme flag `stateDirty` agar layar hanya digambar ulang saat ada perubahan data (anti-flicker).

### F. Manajemen Daya Light Sleep (Fase 4)
* Dipicu oleh tombol khusus (`BTN_SLEEP`). Menggunakan **Light Sleep** (bukan *Deep Sleep*) agar seluruh isi RAM, `song_queue`, dan `globalPlayerState` tetap utuh.
* Alur tidur: tampilkan `"SLEEP MODE"` $\rightarrow$ matikan *backlight* $\rightarrow$ tunggu tombol dilepas $\rightarrow$ aktifkan *GPIO low-level wake-up* $\rightarrow$ `esp_light_sleep_start()`.
* Alur bangun: tekan `BTN_SLEEP` lagi $\rightarrow$ nyalakan *backlight* $\rightarrow$ set `stateDirty = true` $\rightarrow$ bunyi buzzer 1x.

### G. Integrasi WiFi & Spotify Web API via HTTPS + JSON (Fase 5)
* **Autentikasi OAuth2:** Menggunakan `Client ID`, `Client Secret`, dan `Refresh Token` untuk memperoleh `Access Token` secara otomatis tanpa login manual di ESP32.
* **Eksekusi Perintah Nyata:** Menggantikan logika dummy di `CommandExecutorTask` dengan request HTTPS ke endpoint resmi Spotify:
  * `PUT /v1/me/player/play` & `PUT /v1/me/player/pause`
  * `POST /v1/me/player/next` & `POST /v1/me/player/previous`
  * `PUT /v1/me/player/volume?volume_percent=...`
  * `GET /v1/search` (mencari URI lagu dari `song_queue` hasil perintah `!play`) lalu `POST /v1/me/player/queue` atau langsung `PUT /v1/me/player/play`.
* **Sinkronisasi Metadata:** Polling berkala ke `GET /v1/me/player/currently-playing` dan parsing JSON (`ArduinoJson`) untuk memperbarui judul lagu, artis, dan status *playing* pada `globalPlayerState`.

### H. Integrasi MQTT Broker & Dashboard Node-RED / Blynk (Fase 6)
* **Publish Status (ESP32 $\rightarrow$ Dashboard):** Setiap kali `globalPlayerState` berubah (lagu berganti, volume berubah, status play/pause, atau jumlah antrean berubah), ESP32 mempublikasikan payload JSON ke topik MQTT status agar **Node-RED / Blynk** menampilkan *Now Playing* secara *real-time*.
* **Subscribe Perintah (Dashboard $\rightarrow$ ESP32):** ESP32 berlangganan topik MQTT perintah sehingga tombol virtual di Dashboard Node-RED / Blynk dapat mengirim instruksi yang langsung diteruskan ke `command_queue` yang sama.

### I. Stabilisasi & Pemulihan Sistem (Fase 7)
* **Auto-Reconnect Pasca-Sleep:** WiFi dimatikan dengan rapi sebelum *Light Sleep* dan disambung ulang secara *non-blocking* setelah ESP32 bangun. Kalau WiFi masih putus 20 detik setelah percobaan terakhir, koneksi dimulai ulang dari awal.
* **Auto-Refresh Token:** `Access Token` Spotify di-refresh 60 detik sebelum kedaluwarsa (token berlaku 3600 detik), dan request diulang sekali kalau mendapat HTTP `401 Unauthorized`. Refresh token baru dari Spotify disimpan di NVS.
* **Monitoring Kesehatan Sistem:** `HealthTask` mencetak laporan `[Health]` ke Serial Monitor tiap 60 detik (atau saat perintah `health`): uptime, heap bebas (`ESP.getFreeHeap()`), sisa stack setiap task (`uxTaskGetStackHighWaterMark`), sinyal WiFi, jumlah reconnect, dan jumlah refresh token. Detail dan prosedur uji ada di [docs/fase7_stabilitas.md](docs/fase7_stabilitas.md).

---

## 4. Arsitektur FreeRTOS & Alur Data Keseluruhan

### A. Diagram Alur Komunikasi Antar-Task (Fase 0 – Fase 7)

```mermaid
flowchart LR
    subgraph Producers["Producers (Input)"]
        SER[InputSerialTask<br/>Core 0, Prio 1]
        BTN[ButtonModeTask<br/>Core 1, Prio 2]
        TMR[modeTimerHandle<br/>One-Shot 1000ms]
        MQT_IN[MqttDashboardTask<br/>Core 0, Prio 1]
    end

    subgraph Sync["FreeRTOS Sync & Queues"]
        CQ[(command_queue<br/>Cap: 10)]
        SQ[(song_queue<br/>Cap: 10)]
        MS{{mutexState}}
        MD{{mutexDisplay}}
    end

    subgraph Consumers["Consumers, Network & System"]
        EXE[CommandExecutorTask<br/>Core 1, Prio 3]
        SPT[SpotifyClient<br/>WiFi + HTTPS/JSON]
        STATE[(globalPlayerState)]
        DSP[DisplayTask<br/>Core 0, Prio 1]
        PWR[PowerTask<br/>Core 1, Prio 2]
        MQT_OUT[MQTT Publish<br/>Node-RED / Blynk]
        BUZ[buzzerTimerHandle<br/>One-Shot 100ms]
    end

    SER -->|CommandData| CQ
    SER -->|SongRequest| SQ
    SER -.->|Queue Penuh: 2x Beep| BUZ
    BTN -->|CommandData| CQ
    BTN -->|Start/Stop| TMR
    TMR -->|Update Mode| MS
    TMR -.->|1x Beep| BUZ
    MQT_IN -->|Remote Cmd| CQ

    CQ --> EXE
    SQ -->|Pop saat PLAY/NEXT| EXE
    EXE <-->|HTTPS Request| SPT
    EXE <-->|Read/Write| MS
    SPT -->|Sync Now Playing| MS
    MS --- STATE
    DSP -->|Copy Snapshot| MS
    DSP <-->|Lock SPI| MD
    PWR <-->|Sleep Screen| MD
    PWR -->|Set stateDirty| MS
    PWR -.->|Wake-up: 1x Beep| BUZ
    MS -->|Publish JSON| MQT_OUT
```

### B. Ringkasan Konfigurasi Task FreeRTOS

| Nama Task | Fase | Core | Prioritas | Stack | Mekanisme Eksekusi | Tanggung Jawab |
| :--- | :---: | :---: | :---: | :---: | :--- | :--- |
| `CommandExecutorTask` | 0, 5 | Core 1 | 3 | `6144` | Event-driven (`command_queue`) | Mengeksekusi perintah lokal (Fase 0–4) & request HTTPS Spotify API (Fase 5–7) |
| `ButtonModeTask` | 2 | Core 1 | 2 | `4096` | Periodik `20 ms` | Debouncing 3 push button & kontrol `modeTimerHandle` |
| `PowerTask` | 4, 7 | Core 1 | 2 | `4096` | Periodik `50 ms` | Mengelola Light Sleep, wake-up, & mematikan/menyalakan WiFi di sekitar sleep |
| `InputSerialTask` | 1 | Core 0 | 1 | `4096` | Periodik `100 ms` | Membaca Serial Monitor, parsing command & `!play` ke `song_queue` |
| `DisplayTask` | 3 | Core 0 | 1 | `4096` | Periodik `150 ms` | Menyalin `globalPlayerState` saat `stateDirty` & merender layar TFT |
| `MqttDashboardTask` | 6, 7 | Core 0 | 1 | `6144` | Periodik `100 ms` | Menjaga koneksi WiFi/MQTT, publish metadata ke Node-RED/Blynk, & terima remote cmd |
| `HealthTask` | 7 | Core 0 | 1 | `3072` | Periodik `1 s`, laporan tiap `60 s` | Memulihkan WiFi yang putus & mencetak laporan kesehatan sistem ke Serial |

---

## 5. Struktur Folder & Detail Setiap File Program

```text
trackify/
├── platformio.ini               # [Fase 0-6] Konfigurasi board & seluruh lib_deps
├── include/
│   ├── config.h                 # [Fase 0-6] Pinout, timing, kapasitas, & topik MQTT
│   ├── secrets.h                # [Fase 5-6] Kredensial WiFi, Spotify OAuth2, & MQTT (gitignore)
│   ├── app_types.h              # [Fase 0-6] Definisi enum & struct lintas file
│   ├── shared_resources.h       # [Fase 0-6] Deklarasi extern Queue, Mutex, Timer, State
│   ├── command_executor.h       # [Fase 0, 5] Prototipe CommandExecutorTask
│   ├── serial_input.h           # [Fase 1] Prototipe InputSerialTask
│   ├── buzzer_feedback.h        # [Fase 2] Prototipe init & buzzerBeep
│   ├── button_mode.h            # [Fase 2] Prototipe init & ButtonModeTask
│   ├── display_ui.h             # [Fase 3] Prototipe init, DisplayTask, & sleep UI
│   ├── power_manager.h          # [Fase 4, 7] Prototipe init & PowerTask
│   ├── spotify_client.h         # [Fase 5, 7] Prototipe WiFi, OAuth2, & Spotify HTTPS API
│   ├── mqtt_dashboard.h         # [Fase 6, 7] Prototipe MQTT client & MqttDashboardTask
│   ├── wifi_manager.h           # [Fase 7] Prototipe pemulihan WiFi & WiFi di sekitar sleep
│   └── system_monitor.h         # [Fase 7] Prototipe HealthTask & registrasi task
└── src/
    ├── main.cpp                 # [Fase 0-7] Entry point, init seluruh modul, & create tasks
    ├── shared_resources.cpp     # [Fase 0] Alokasi asli Queue, Mutex, Timer, State
    ├── command_executor.cpp     # [Fase 0, 5] Eksekutor perintah & integrasi SpotifyClient
    ├── serial_input.cpp         # [Fase 1] Parser Serial Monitor & song_queue (maks 10)
    ├── buzzer_feedback.cpp      # [Fase 2] Buzzer non-blocking berbasis One-Shot Timer
    ├── button_mode.cpp          # [Fase 2] Debouncing 3 tombol & One-Shot Timer long-press
    ├── display_ui.cpp           # [Fase 3] Rendering UI layar TFT 1.77" 160x128
    ├── power_manager.cpp        # [Fase 4, 7] Light Sleep, wake-up, & trigger reconnect
    ├── spotify_client.cpp       # [Fase 5, 7] Implementasi HTTPSClient, OAuth2, & ArduinoJson
    ├── mqtt_dashboard.cpp       # [Fase 6, 7] Implementasi PubSubClient & sync Dashboard
    ├── wifi_manager.cpp         # [Fase 7] wifiMaintain(), penghitung reconnect, WiFi off/on saat sleep
    └── system_monitor.cpp       # [Fase 7] Laporan kesehatan stack, heap, uptime, & WiFi
```

### Rincian Spesifikasi per File

1. **`platformio.ini` `[Fase 0–6]`**
   * Konfigurasi `espressif32`, `board = esp32dev`, `framework = arduino`, `monitor_speed = 115200`.
   * Library eksternal (`lib_deps`): `Adafruit GFX Library`, `Adafruit ST7735 and ST7789 Library` (Fase 3), `bblanchon/ArduinoJson` (Fase 5), dan `knolleary/PubSubClient` (Fase 6).
2. **`include/config.h` `[Fase 0–6]`**
   * Menyimpan seluruh konstanta pin GPIO, kapasitas Queue (`CMD_QUEUE_CAP = 10`, `SONG_QUEUE_CAP = 10`), panjang buffer `char[]` (`TITLE_MAX_LEN = 40`, `ARTIST_MAX_LEN = 32`), parameter timing (`DEBOUNCE_MS = 50`, `MODE_HOLD_MS = 1000`, `BUZZER_PULSE_MS = 100`), parameter volume, serta nama topik MQTT (publish status & subscribe command).
3. **`include/secrets.h` `[Fase 5–6]`**
   * Menyimpan kredensial sensitif (`WIFI_SSID`, `WIFI_PASS`, `SPOTIFY_CLIENT_ID`, `SPOTIFY_CLIENT_SECRET`, `SPOTIFY_REFRESH_TOKEN`, `MQTT_BROKER`, `MQTT_PORT`, `MQTT_USER`, `MQTT_PASS`). Wajib dimasukkan ke `.gitignore`.
4. **`include/app_types.h` `[Fase 0–6]`**
   * Mendefinisikan `enum CommandType` (6 instruksi), `enum ButtonMode` (3 mode), `struct CommandData`, `struct SongRequest`, dan `struct PlayerState` (termasuk flag `stateDirty`, `mqttDirty`, dan status koneksi `wifiConnected`). Seluruh teks memakai `char[]` tetap agar aman di FreeRTOS Queue.
5. **`shared_resources.h/.cpp` `[Fase 0]`**
   * Mengalokasikan dan menginisialisasi `command_queue`, `song_queue`, `mutexState`, `mutexDisplay`, `modeTimerHandle`, `buzzerTimerHandle`, dan `globalPlayerState`, beserta fungsi helper `getModeName()` dan `getCommandName()`.
6. **`command_executor.h/.cpp` `[Fase 0, 5]`**
   * Mengambil perintah dari `command_queue` dan melakukan *pop* dari `song_queue` saat `CMD_PLAY`/`CMD_NEXT`.
   * Pada Fase 0–4 bekerja sebagai *Dummy Executor*; pada Fase 5 memanggil fungsi di `spotify_client.cpp` untuk mengirim request HTTPS nyata ke Spotify Web API lalu memperbarui `globalPlayerState` (dengan `mutexState`).
7. **`serial_input.h/.cpp` `[Fase 1]`**
   * `InputSerialTask` mem-parsing perintah teks general dan `!play <judul> | <artis>`. Memvalidasi kapasitas `song_queue` (maks 10); jika penuh mencetak `[WARN]` dan memanggil `buzzerBeep(2)`.
8. **`buzzer_feedback.h/.cpp` `[Fase 2]`**
   * Menyediakan `initBuzzerFeedback()` dan `buzzerBeep(uint8_t count)` secara *non-blocking* berbasis One-Shot Software Timer (`buzzerTimerHandle`).
9. **`button_mode.h/.cpp` `[Fase 2]`**
   * `ButtonModeTask` membaca 3 push button (`BTN_ACT1`, `BTN_ACT2`, `BTN_MODE`) dengan debouncing `50 ms`, mengendalikan `modeTimerHandle` (`1000 ms`) untuk pergantian mode, dan mengirim `CommandData` ke `command_queue`.
10. **`display_ui.h/.cpp` `[Fase 3]`**
    * `DisplayTask` menyalin `globalPlayerState` secara singkat via `mutexState` (*snapshot pattern*), lalu menggambar antarmuka ke TFT `1.77" 160x128` (`Adafruit_ST7735`) di dalam `mutexDisplay`. Menyediakan helper `displayShowSleepScreen()` dan `displaySetBacklight()`.
11. **`power_manager.h/.cpp` `[Fase 4, 7]`**
    * `PowerTask` mendeteksi penekanan `BTN_SLEEP`, mematikan layar, menjalankan `esp_light_sleep_start()` dengan *GPIO wake-up*, menyalakan kembali layar saat bangun, membunyikan buzzer 1x, dan di Fase 7 mematikan WiFi sebelum sleep lalu menyambungkannya lagi setelah bangun.
12. **`spotify_client.h/.cpp` `[Fase 5, 7]`**
    * Mengelola koneksi WiFi (`WiFi.h`), klien TLS (`WiFiClientSecure` + `HTTPClient`), autentikasi & *auto-refresh* Spotify OAuth2 `Access Token`, pencarian URI lagu (`GET /v1/search`), eksekusi kontrol playback, serta polling metadata *Now Playing* dengan `ArduinoJson`.
13. **`mqtt_dashboard.h/.cpp` `[Fase 6, 7]`**
    * `MqttDashboardTask` mengelola koneksi ke MQTT Broker (`PubSubClient`), mempublikasikan JSON status `globalPlayerState` ke Dashboard **Node-RED / Blynk** setiap kali `mqttDirty` aktif, dan mem-parsing pesan masuk dari topik subscribe untuk dikirim ke `command_queue`.
14. **`src/main.cpp` `[Fase 0–7]`**
    * Menginisialisasi Serial, seluruh modul `init...()`, koneksi awal WiFi/Spotify/MQTT (Fase 5–6), lalu membuat seluruh task FreeRTOS menggunakan `xTaskCreatePinnedToCore`. Di Fase 7 juga membuat `HealthTask` dan mendaftarkan semua task untuk dipantau.
15. **`wifi_manager.h/.cpp` `[Fase 7]`**
    * `wifiMaintain()` (dipanggil `HealthTask` tiap detik) mencatat putus/sambung WiFi dan memulai ulang koneksi kalau masih putus 20 detik setelah percobaan terakhir. `wifiPrepareForSleep()` / `wifiResumeAfterSleep()` dipanggil `PowerTask` di sekitar Light Sleep.
16. **`system_monitor.h/.cpp` `[Fase 7]`**
    * `HealthTask` mencetak laporan `[Health]` (uptime, heap, sisa stack setiap task, WiFi, reconnect, refresh token) dan peringatan `[WARN]` kalau stack < 512 byte atau heap < 20 KB.

---

## 6. Kontrak Interface I/O & Layanan Eksternal

### A. Kontrak Sinyal Logika I/O (Acuan Software di `config.h`)

| Makro di Kode | GPIO Default | Mode / Sinyal di Program | Catatan Kontrak Software |
| :--- | :---: | :--- | :--- |
| `BTN_ACT1_PIN` | `32` | `INPUT_PULLUP` (Active LOW) | Aksi 1 sesuai mode aktif (`PLAY` / `NEXT` / `VOL+`) |
| `BTN_ACT2_PIN` | `33` | `INPUT_PULLUP` (Active LOW) | Aksi 2 sesuai mode aktif (`PAUSE` / `PREV` / `VOL-`) |
| `BTN_MODE_PIN` | `25` | `INPUT_PULLUP` (Active LOW) | Mulai One-Shot Timer `1000 ms` saat `LOW` |
| `BTN_SLEEP_PIN` | `26` | `INPUT_PULLUP` (Active LOW) | Wajib pin yang mendukung *ESP32 Light Sleep GPIO wake-up* |
| `BUZZER_PIN` | `27` | `OUTPUT` (Active HIGH) | Asumsi *active buzzer*; jika *passive buzzer*, driver perlu diubah ke `tone()` |
| `TFT_CS / DC / RST / BL` | `5 / 16 / 4 / 17` | SPI ST7735 + Backlight `HIGH` | Driver `Adafruit_ST7735` (`INITR_BLACKTAB`); pin `SCK`/`MOSI` SPI default (`18`/`23`) |

### B. Prasyarat Layanan Eksternal (Fase 5 – Fase 7)
* **Spotify Developer App & Akun Premium:** Endpoint kontrol playback Spotify Web API mewajibkan akun **Spotify Premium** dan minimal satu perangkat Spotify sedang aktif.
* **MQTT Broker & Dashboard:** Broker MQTT (misal HiveMQ / Mosquitto) yang terhubung dengan flow **Node-RED** atau template **Blynk** untuk menampilkan metadata JSON (`title`, `artist`, `isPlaying`, `volume`, `mode`, `queuedCount`) dan mengirim perintah balik.

---

## 7. Skenario Verifikasi End-to-End (Fase 0 – Fase 7)

1. **Verifikasi Queue 10 Lagu (Fase 1):** Kirim 11 perintah `!play` lewat Serial Monitor $\rightarrow$ 10 lagu pertama masuk (`Q:10/10`), lagu ke-11 ditolak dengan log `[WARN]` dan 2x beep buzzer.
2. **Verifikasi Tombol Mode & Aksi (Fase 2–3):** Tahan `BTN_MODE` $\ge 1$ detik $\rightarrow$ mode berganti siklis, 1x beep, footer TFT berubah; tekan `BTN_ACT1`/`BTN_ACT2` di tiap mode dan pastikan `PLAY/PAUSE`, `NEXT/PREV`, `VOL+/VOL-` bekerja.
3. **Verifikasi Light Sleep (Fase 4):** Tekan `BTN_SLEEP` $\rightarrow$ layar menampilkan `"SLEEP MODE"` lalu mati. Tekan lagi $\rightarrow$ sistem bangun dengan 1x beep dan seluruh isi `song_queue` serta `globalPlayerState` tetap utuh.
4. **Verifikasi Spotify API (Fase 5):** Tekan tombol `PLAY`, `NEXT`, `VOL+`, atau kirim `!play <judul>` $\rightarrow$ aplikasi Spotify di HP/laptop merespons sesuai perintah dan layar TFT menampilkan judul lagu aktual dari JSON Spotify.
5. **Verifikasi MQTT & Dashboard (Fase 6):** Ubah lagu/volume dari tombol fisik $\rightarrow$ Dashboard Node-RED/Blynk otomatis ter-update; klik tombol kontrol di Dashboard $\rightarrow$ ESP32 menerima pesan MQTT dan mengeksekusi perintah ke Spotify.
6. **Verifikasi Stabilitas (Fase 7):** Uji putus-sambung WiFi, bangun dari Light Sleep lalu langsung tekan tombol aksi, serta jalankan sistem > 1 jam untuk memastikan *auto-refresh* token Spotify berjalan tanpa crash. Prosedur lengkap dan tabel hasil ada di [docs/fase7_stabilitas.md](docs/fase7_stabilitas.md).