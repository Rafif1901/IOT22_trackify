# Fase 7: Stabilisasi, Monitoring & Uji Jangka Panjang

Fase ini tidak menambah fitur yang terlihat oleh pengguna. Fokusnya membuat sistem tetap jalan lama tanpa crash dan bisa dibuktikan lewat data di Serial Monitor. Isinya ada lima:

1. **Refresh access token otomatis**: token Spotify di-refresh sebelum kedaluwarsa, jadi perintah tetap berhasil setelah lebih dari 1 jam.
2. **Refresh token disimpan di NVS**: kalau Spotify mengirim refresh token baru, token itu tetap dipakai setelah restart.
3. **WiFi di sekitar Light Sleep**: WiFi dimatikan dengan rapi sebelum tidur dan disambung lagi setelah bangun.
4. **Pemulihan WiFi**: koneksi dimulai ulang kalau WiFi putus terlalu lama.
5. **Monitoring kesehatan sistem**: sisa stack setiap task, heap, uptime, sinyal WiFi, jumlah reconnect, dan jumlah refresh token.

## Ringkasan perubahan

| File | Perubahan |
| :--- | :--- |
| `src/spotify_client.cpp`, `include/spotify_client.h` | Access token di-refresh 60 detik sebelum kedaluwarsa dan diulang sekali saat dapat HTTP 401. Refresh token baru disimpan ke NVS (`Preferences`) dengan fallback ke `secrets.h`. Penghitung refresh token. `setInsecure()` diatur sebelum connect. |
| `src/wifi_manager.cpp`, `include/wifi_manager.h` | **Baru.** `wifiMaintain()` untuk memulihkan WiFi yang putus lebih dari 20 detik, penghitung reconnect, dan `wifiPrepareForSleep()` / `wifiResumeAfterSleep()`. |
| `src/power_manager.cpp` | WiFi dimatikan sebelum Light Sleep dan disambung lagi setelah bangun. |
| `src/system_monitor.cpp`, `include/system_monitor.h` | **Baru.** `HealthTask` (core 0, prio 1, stack 3072 byte): memanggil `wifiMaintain()` tiap detik dan mencetak laporan kesehatan tiap 60 detik. |
| `src/serial_input.cpp` | Perintah baru `health`. |
| `src/main.cpp` | Membuat `HealthTask` dan mendaftarkan semua task untuk dipantau. |
| `include/config.h` | Konstanta `SPOTIFY_TOKEN_MARGIN_S`, `HEALTH_*`, dan `WIFI_RECOVER_MS`. |

## 1. Refresh access token otomatis

Access token Spotify berlaku 3600 detik. Di Fase 5 token hanya diambil saat boot, sehingga setelah sekitar 1 jam semua perintah gagal dengan HTTP 401. Sekarang:

- Sebelum setiap request, token di-refresh kalau sudah lewat `expires_in - 60` detik sejak refresh terakhir.
- Kalau Spotify tetap menjawab **401** (misalnya token dicabut), token di-refresh lalu request diulang **sekali**.
- Setiap refresh yang berhasil menambah penghitung `token refresh` di laporan `[Health]`.

Log saat refresh:

```
[Spotify] Access token OK (expires in 3600s)
```

## 2. Refresh token di NVS

Spotify kadang mengembalikan **refresh token baru** saat refresh. Kalau hanya disimpan di RAM, setelah restart ESP32 kembali memakai token lama dari `secrets.h` yang bisa saja sudah tidak berlaku.

- Token baru disimpan ke NVS (namespace `spotify`) dan dipakai lagi saat boot. Log-nya: `[Spotify] Using refresh token saved in NVS`.
- Token di NVS hanya dipakai kalau `SPOTIFY_REFRESH_TOKEN` di `secrets.h` **masih sama** dengan saat token itu disimpan. Jadi kalau kamu mengganti token di `secrets.h`, token baru itulah yang dipakai.
- Kalau token dari NVS ditolak Spotify (HTTP 400/401), firmware kembali ke token `secrets.h` dan menghapus isi NVS.

## 3. WiFi di sekitar Light Sleep

ESP-IDF tidak mempertahankan koneksi WiFi selama Light Sleep. Alurnya sekarang:

```
PowerTask
   │ tombol sleep ditekan
   ├── layar sleep + backlight mati
   ├── wifiPrepareForSleep()   WiFi.disconnect() + WIFI_OFF
   ├── esp_light_sleep_start()
   │   ... tidur ...
   ├── wifiResumeAfterSleep()  WIFI_STA + WiFi.begin() (non-blocking)
   └── backlight nyala + 1x beep
```

Perintah yang dikirim tepat setelah bangun bisa gagal (`WiFi not connected`, 2x beep) karena WiFi belum tersambung. Itu wajar, dan perintah berikutnya berhasil setelah WiFi tersambung (sekitar 2–5 detik).

## 4. Pemulihan WiFi

Auto-reconnect bawaan ESP32 kadang tidak tersambung lagi, misalnya setelah router atau hotspot dimatikan cukup lama. `wifiMaintain()` dipanggil `HealthTask` tiap detik dan:

- mencetak `[WiFi] Disconnected` / `[WiFi] Connected (IP ..., RSSI ... dBm)` saat status berubah,
- menambah penghitung reconnect setiap kali tersambung lagi setelah sempat putus (termasuk setelah sleep),
- menjalankan `WiFi.disconnect()` lalu `WiFi.begin()` ulang **kalau WiFi masih putus 20 detik setelah percobaan terakhir**:

```
[WiFi] Still disconnected after 20 s, restarting connection...
```

Selama Light Sleep fungsi ini tidak melakukan apa-apa, supaya tidak bentrok dengan PowerTask.

## 5. Monitoring kesehatan sistem

`HealthTask` membuat laporan 10 detik setelah boot, lalu **setiap 60 detik**. Contoh di Serial Monitor:

```
[Health] up 01:02:05 | heap 154320 B (min 121880, max block 110580)
[Health] WiFi up (RSSI -61 dBm), reconnect 1 | token refresh 2
[Health] stack free (byte): COMMAND=5200/10240 BUTTON=2600/4096 POWER=2700/4096 SERIAL=2500/4096 DISPLAY=1900/4096 HEALTH=1500/3072
```

| Nilai | Arti | Yang perlu diperhatikan |
| :--- | :--- | :--- |
| `heap` | Heap bebas saat ini | Harus stabil. Kalau turun terus dari jam ke jam, berarti ada **memory leak**. |
| `min` | Heap terendah sejak boot | Titik paling kritis, biasanya saat handshake TLS. Jangan sampai mendekati 0. |
| `max block` | Blok heap terbesar | Kalau jauh lebih kecil dari `heap`, heap terfragmentasi. TLS butuh blok besar (sekitar 40 KB). |
| `stack free` | Sisa stack **paling sedikit** yang pernah terjadi (*high water mark*) per task, dalam **byte**, dari total stack | Di bawah sekitar 512 byte berarti rawan *stack overflow*, jadi naikkan ukuran stack task itu. Jauh di atas 2 KB berarti stack bisa dikecilkan untuk menghemat RAM. |
| `reconnect` | Berapa kali WiFi tersambung ulang setelah sempat putus (termasuk setelah sleep) | Naik sedikit itu wajar. Kalau naik terus tanpa sebab, sinyal WiFi bermasalah. |
| `token refresh` | Berapa kali access token Spotify berhasil di-refresh | Setelah lebih dari 1 jam harus **minimal 2** (sekali saat boot, sekali setelah sekitar 59 menit). Ini bukti auto-refresh berjalan. |

**Peringatan otomatis.** Kalau sisa stack suatu task di bawah 512 byte, atau heap bebas di bawah 20.000 byte, Serial mencetak `[Health] [WARN] ...`. Peringatan hanya dicetak sekali saat kondisi itu pertama terjadi, tidak berulang di setiap laporan.

**Laporan saat itu juga:** ketik `health` di Serial Monitor.

## Prosedur uji (Spec §7 no. 6)

Siapkan ESP32 dengan kredensial WiFi dan Spotify lengkap di `include/secrets.h`, lalu buka Serial Monitor (115200). **Simpan log Serial Monitor** sebagai bukti, misalnya dari terminal PowerShell: `pio device monitor | Tee-Object -FilePath log_fase7.txt`.

### A. Putus-sambung WiFi

1. Saat semuanya tersambung, matikan hotspot atau router.
2. Harapan: muncul `[WiFi] Disconnected`, perintah Spotify gagal dengan 2x beep, dan **tidak ada crash/reboot**.
3. Biarkan mati lebih dari 30 detik. Log `[WiFi] Still disconnected after ... s, restarting connection...` muncul berkala.
4. Nyalakan lagi hotspot. Dalam sekitar 20 detik muncul `[WiFi] Connected`, perintah kembali berhasil, dan `reconnect` di laporan bertambah 1.

### B. Sleep lalu langsung tekan tombol

1. Tekan tombol sleep. Layar menampilkan layar sleep lalu mati.
2. Bangunkan ESP32, lalu **langsung** tekan tombol aksi (misalnya PLAY).
3. Harapan: tidak crash. Perintah pertama mungkin gagal (`WiFi not connected`, 2x beep), dan itu wajar. Setelah sekitar 2–5 detik muncul `[WiFi] Connected` dan perintah berikutnya berhasil.
4. Ulangi 5–10 kali berturut-turut.

### C. Jalan lebih dari 1 jam

1. Biarkan sistem menyala **minimal 70 menit** dengan Spotify memutar lagu. Sesekali kirim perintah dari tombol atau Serial.
2. Catat laporan `[Health]` di menit ke-1, 30, 60, dan 70, lalu isi tabel berikut untuk laporan:

| Menit | Uptime | Heap bebas | Heap min | Max block | Stack terendah (task) | Token refresh | Reconnect WiFi |
| :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| 1 | | | | | | | |
| 30 | | | | | | | |
| 60 | | | | | | | |
| 70 | | | | | | | |

3. Kriteria lulus:
   - Uptime terus naik (tidak pernah kembali ke 0, artinya **tidak ada reboot**).
   - `token refresh` minimal **2** setelah menit ke-60, dan perintah Spotify tetap berhasil setelahnya.
   - Heap bebas **tidak turun terus-menerus**. Naik-turun sedikit itu normal.
   - Tidak ada `[Health] [WARN]`.

## Catatan

- **Ukuran stack.** Setelah uji lebih dari 1 jam, lihat nilai `stack free`. Task yang sisanya jauh di atas 2 KB bisa dikecilkan stack-nya di `main.cpp` untuk menghemat RAM. Sisakan margin minimal sekitar 1 KB.
- **Menghapus token di NVS secara manual:** cukup ganti `SPOTIFY_REFRESH_TOKEN` di `secrets.h`. Token NVS lama otomatis diabaikan.
