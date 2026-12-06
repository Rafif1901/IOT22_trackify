# Trackify: ESP32 IoT Spotify Remote Controller

Trackify adalah remote Spotify berbasis ESP32 dan FreeRTOS. Perangkat ini mengendalikan pemutaran musik lewat tombol fisik atau Serial Monitor, lalu menampilkan lagu yang sedang diputar pada layar TFT. Musik tetap diputar dari HP atau laptop pengguna.

**Kelompok 22**

| Nama | Tanggung jawab |
| :--- | :--- |
| Muhammad Rafif Batubara | Firmware inti: queue, mutex, input serial, tombol, buzzer, layar, dan light sleep (Fase 0–4) |
| Nadia Izzati | WiFi, OAuth 2.0, dan Spotify Web API (Fase 5) |
| Diandra Pramesti Wicaksono | Penyiapan komponen dan perakitan rangkaian, penyusunan laporan akhir |
| Kamila Salma Fathiyya | Stabilitas dan pemantauan sistem (Fase 6) |
| Eugenia Huwaida Imtinan | Layar TFT, antarmuka layar, dan pengujian fungsional |

Video Demo Trackify :
[![Demo Trackify](docs/images/thumbnail_demo.png)](https://youtu.be/EW0ltS1JdLM?si=5OTu7Xlw2fQ_0MHE)

---

## I. Introduction

### Masalah

Mengganti lagu atau mengatur volume biasanya mengharuskan pengguna membuka aplikasi di HP atau komputer. Saat belajar atau bekerja, hal ini dapat mengganggu fokus. Pengendali berbasis mikrokontroler dengan satu loop utama juga berisiko tersendat ketika harus membaca tombol, memperbarui layar, dan menunggu respons jaringan sekaligus.

### Solusi

Trackify menyediakan kendali fisik dan layar *now playing* yang terpisah dari HP. FreeRTOS membagi pekerjaan ke beberapa task agar input, layar, dan komunikasi jaringan berjalan konkuren. Informasi lagu yang sedang diputar ditampilkan langsung pada layar TFT di perangkat.

### Fitur

- **Dua sumber kendali:** tombol fisik dan Serial Monitor.
- **Perintah pemutaran:** play, pause, next, previous, volume naik, dan volume turun.
- **Antrean lagu:** hingga 10 permintaan lewat `!play <judul> | <artis>`.
- **Layar TFT:** cover album, judul, artis, status, progress bar, volume, jumlah antrean, dan fungsi tombol.
- **Light sleep:** lampu latar dan WiFi dimatikan, sedangkan antrean lagu tetap tersimpan.
- **Pemulihan otomatis:** WiFi disambungkan kembali, serta access token Spotify diperbarui sendiri.
- **Pemantauan sistem:** sisa stack, heap, dan jumlah reconnect dilaporkan ke Serial Monitor setiap 60 detik.

### Modul praktikum yang diterapkan (6 modul)

| Modul | Penerapan |
| :--- | :--- |
| 2. Task Management | Enam task dengan prioritas berbeda pada dua core |
| 3. Memory Management & Queue | `command_queue`, `song_queue`, serta pemantauan stack dan heap |
| 4. Deadlock & Synchronization | Mutex untuk data pemutar dan layar |
| 5. Software Timer & Hardware Interrupt | Software timer untuk mode tombol dan buzzer |
| 7. MQTT, HTTP, WiFi | Koneksi WiFi dan Spotify Web API melalui HTTPS |
| 8. Power Management | Light sleep dengan wake-up melalui GPIO |

## II. Implementation

### Perangkat keras

| Komponen | Pin ESP32 |
| :--- | :--- |
| Tombol Aksi 1 | GPIO 32 |
| Tombol Aksi 2 | GPIO 33 |
| Tombol Mode | GPIO 25 |
| Tombol Sleep | GPIO 26 |
| Buzzer aktif | GPIO 27 |
| TFT ST7735 1,77" (160 × 128) | SCK 18, SDA 23, CS 5, DC 16, RES 4, BL 17 |

Tombol dihubungkan ke ground dan memakai pull-up internal. ESP32 mendapat daya dari USB.

![Skema rangkaian](docs/images/gambar1_skema_rangkaian.png)

![Rangkaian Fisik Trackify](docs/images/gambar4_rangkaian_fisik.jpeg)


### Arsitektur perangkat lunak

Task input hanya memasukkan perintah ke queue. `CommandExecutorTask` menjalankannya satu per satu dan menjadi satu-satunya task yang berkomunikasi dengan Spotify.

![Arsitektur Task](docs/images/gambar2_arsitektur_freertos.png)

| Task | Core | Prioritas | Stack (byte) | Tugas |
| :--- | :---: | :---: | :---: | :--- |
| `CommandExecutorTask` | 1 | 3 | 8192 | Menjalankan perintah dan sinkronisasi Spotify |
| `ButtonModeTask` | 1 | 2 | 4096 | Membaca tombol aksi dan mode setiap 20 ms |
| `PowerTask` | 1 | 2 | 4096 | Membaca tombol sleep dan menjalankan light sleep |
| `InputSerialTask` | 0 | 1 | 4096 | Membaca perintah dari Serial Monitor |
| `DisplayTask` | 0 | 1 | 6144 | Memperbarui layar setiap 150 ms |
| `HealthTask` | 0 | 1 | 3072 | Melaporkan stack, heap, dan koneksi; memulihkan WiFi yang putus |

`CommandExecutorTask` ditempatkan di core 1 karena enkripsi TLS memerlukan waktu prosesor yang besar, sedangkan `DisplayTask` di core 0 agar layar tidak berebut prosesor dengan proses tersebut.

Alur kerja `CommandExecutorTask`:

![Flowchart CommandExecutorTask](docs/images/gambar3_flowchart_executor.png)

### Library

`Adafruit GFX`, `Adafruit ST7735 and ST7789`, `TJpg_Decoder`, dan `ArduinoJson`. Semuanya diunduh otomatis oleh PlatformIO saat build pertama.

### Cara menjalankan

Prasyarat: PlatformIO, akun Spotify Premium, dan WiFi 2,4 GHz.

1. Clone repository ini dan buka dengan PlatformIO.
2. Salin `include/secrets_example.h` menjadi `include/secrets.h`, lalu isi kredensial WiFi dan Spotify. File ini tidak ikut di-commit. Cara mendapatkan refresh token ada di [docs/fase5_spotify.md](docs/fase5_spotify.md).
3. Build dan upload, lalu buka Serial Monitor pada 115200 baud:
   ```
   pio run -t upload
   pio device monitor
   ```

Tanpa kredensial Spotify, firmware berjalan dalam mode offline yang menyimulasikan pemutaran.

### Cara menggunakan

Tahan tombol Mode selama 1 detik untuk mengganti mode.

| Mode | Aksi 1 | Aksi 2 |
| :--- | :--- | :--- |
| Playback | Play | Pause |
| Track | Next | Previous |
| Volume | Volume +10% | Volume -10% |

Serial Monitor menerima perintah berikut:

| Perintah | Fungsi |
| :--- | :--- |
| `play`, `pause`, `next`, `prev` | Kontrol pemutaran |
| `vol+`, `vol-`, `vol <0-100>` | Pengaturan volume |
| `!play <judul> \| <artis>` | Menambahkan lagu ke antrean. Lagu diputar saat `next`, atau `play` jika tidak ada lagu aktif |
| `health` | Menampilkan laporan kondisi sistem |

Buzzer berbunyi satu kali saat mode berganti atau perangkat bangun. Dua bunyi berarti permintaan gagal, lagu tidak ditemukan, atau antrean penuh.

### Struktur repository

```
include/    header, konfigurasi pin, dan template kredensial
src/        kode firmware, satu file per modul
tools/      skrip pengambil refresh token Spotify
docs/       dokumentasi tiap fase, spesifikasi awal, dan gambar
```

## III. Testing and Evaluation

### Uji fungsional

<!-- TODO: isi kolom Hasil setelah pengujian di alat. Samakan dengan Tabel 12 di laporan. -->

| No. | Pengujian | Hasil yang diharapkan | Hasil |
| :---: | :--- | :--- | :---: |
| T1 | Batas antrean lagu | Permintaan ke-11 ditolak dengan dua bunyi buzzer | Berhasil |
| T2 | Mode tombol | Mode berganti setelah tombol ditahan 1 detik | Berhasil |
| T3 | Kontrol Spotify | Spotify menjalankan setiap perintah | Berhasil |
| T4 | Permintaan lagu | Lagu dari antrean diputar setelah Next | Gagal |
| T5 | Sinkronisasi dan tampilan | Layar mengikuti lagu di Spotify dalam sekitar 5 detik | Berhasil |
| T6 | Light sleep | Antrean tetap utuh dan WiFi tersambung kembali setelah bangun | Berhasil |
| T7 | Pemulihan WiFi | WiFi tersambung kembali tanpa reboot | Berhasil |
| T8 | Ketahanan sistem | Berjalan minimal 70 menit tanpa reboot | Berhasil |
| T9 | Konkurensi | Tombol dan layar tetap merespons saat permintaan Spotify berjalan | Berhasil |
| T10 | Umpan balik kegagalan | Dua bunyi buzzer dan pesan kesalahan di Serial Monitor | Berhasil |

### Keterbatasan

- Perubahan dari aplikasi Spotify baru terlihat setelah sinkronisasi berikutnya, hingga sekitar 5 detik.
- Perangkat memerlukan akun Spotify Premium, aplikasi Spotify yang aktif, dan koneksi internet.
- Status perangkat hanya dapat dipantau melalui layar TFT dan Serial Monitor, belum ada antarmuka pemantauan jarak jauh.
- Perintah `!play` tanpa nama artis dapat menghasilkan lagu yang tidak sesuai permintaan.

## IV. Conclusion


Trackify adalah perangkat berbasis ESP32 yang mengendalikan Spotify dan menampilkan lagu yang sedang diputar tanpa membuka aplikasi. Pengguna memberi perintah lewat tombol fisik dan Serial Monitor dan informasi lagu tampil di layar TFT. Firmware menjalankan enam task FreeRTOS pada dua core, dengan queue untuk menyalurkan perintah, mutex untuk melindungi data bersama, serta software timer untuk mode tombol dan buzzer. Proyek ini menerapkan enam modul praktikum, termasuk komunikasi HTTPS melalui WiFi dan power management.

Dari 10 uji fungsional, 9 berhasil. 8 dari 9 kriteria penerimaan terpenuhi sepenuhnya. Kriteria 3 baru terpenuhi sebagian, karena pencarian lagu lewat !play tanpa nama artis belum selalu menghasilkan lagu yang diminta (T4). Untuk kedepannya, selalu isi judul dan artis dengan format !play <judul> | <artis>.

Menempatkan seluruh komunikasi Spotify pada satu task menyederhanakan sinkronisasi, tetapi menimbulkan waktu tunggu antarperintah. Pengembangan berikutnya bisa berfokus pada respons tombol saat jaringan sibuk, pemeriksaan kecocokan hasil pencarian lagu, pengukuran konsumsi daya, dan antarmuka pemantauan jarak jauh.

## V. References

1. Espressif Systems, "ESP32 Series Datasheet." [Online]. Available: <https://www.espressif.com/sites/default/files/documentation/esp32_datasheet_en.pdf>
2. Adafruit Industries, "Adafruit-ST7735-Library," GitHub. [Online]. Available: <https://github.com/adafruit/Adafruit-ST7735-Library>
3. Bodmer, "TJpg_Decoder," GitHub. [Online]. Available: <https://github.com/Bodmer/TJpg_Decoder>
4. B. Blanchon, "ArduinoJson 7 Documentation." [Online]. Available: <https://arduinojson.org/v7/>
5. Espressif Systems, "ESP-IDF FreeRTOS (SMP)," *ESP-IDF Programming Guide v4.4*. [Online]. Available: <https://docs.espressif.com/projects/esp-idf/en/v4.4/esp32/api-guides/freertos-smp.html>
6. FreeRTOS, "FreeRTOS software timers." [Online]. Available: <https://www.freertos.org/Documentation/02-Kernel/02-Kernel-features/05-Software-timers/01-Software-timers>
7. Spotify, "Web API," *Spotify for Developers*. [Online]. Available: <https://developer.spotify.com/documentation/web-api>
8. D. Hardt, Ed., "The OAuth 2.0 Authorization Framework," RFC 6749, Oct. 2012. [Online]. Available: <https://www.rfc-editor.org/rfc/rfc6749>
9. Spotify, "Refreshing tokens," *Spotify for Developers*. [Online]. Available: <https://developer.spotify.com/documentation/web-api/tutorials/refreshing-tokens>
10. Espressif Systems, "Sleep Modes," *ESP-IDF Programming Guide v4.4*. [Online]. Available: <https://docs.espressif.com/projects/esp-idf/en/v4.4/esp32/api-reference/system/sleep_modes.html>
11. Spotify, "Start/Resume Playback," *Web API Reference*. [Online]. Available: <https://developer.spotify.com/documentation/web-api/reference/start-a-users-playback>