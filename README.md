# ESP8266 BASED DIGITAL CLOCK

Proyek jam digital pintar (*Smart Clock*) berbasis mikrokontroler **ESP8266 (Wemos D1 Mini)** yang menggunakan **Network Time Protocol (NTP)** untuk sinkronisasi waktu secara otomatis dan akurat melalui koneksi internet.

Perangkat ini mampu menampilkan informasi **jam, menit, detik, tanggal, bulan, tahun**, serta dilengkapi fitur **alarm** yang dapat dikonfigurasi secara nirkabel melalui antarmuka web lokal (*Access Point*). Sebagai ornamen visual tambahan, proyek ini menggunakan layar kedua (TFT LCD) untuk menampilkan **animasi ringan** berformat RGB565 secara *non-blocking*.

---

## ✨ Fitur Utama

* **Sinkronisasi Waktu Otomatis (NTP):** Mengambil waktu akurat dari server NTP (`pool.ntp.org` & `time.google.com`) dengan zona waktu default **WIB (UTC+7)**.
* **Dual Display System:**
  * **OLED SSD1306 (0.96"):** Menampilkan informasi utama berupa tanggal (`DD/MM/YYYY`), waktu *real-time* (`HH:MM:SS`), serta status dan jadwal alarm.
  * **TFT ST7735 (1.44" / 128x128):** Menampilkan animasi *sprite* berulang (16 frame, RGB565) yang dibaca langsung dari memori internal **LittleFS**.
* **Web Setup Alarm (Access Point Mode):** Pengaturan jam alarm dan status aktif/nonaktif melalui halaman web lokal tanpa perlu memodifikasi ulang kode.
* **Penyimpanan Permanen (EEPROM):** Pengaturan alarm tersimpan di memori EEPROM sehingga tidak hilang meskipun perangkat dimatikan atau kehilangan daya.
* **Kontrol Sensor Sentuh (TTP223):**
  * **Sentuh Singkat (*Tap*):** Mematikan bunyi alarm seketika saat alarm aktif.
  * **Tahan 2 Detik (*Long Press*):** Mengaktifkan atau menonaktifkan mode *Web Setup* (*Access Point*).
* **Auto-Timeout Web Server:** Mode Access Point akan otomatis mati setelah 10 menit tanpa aktivitas untuk menghemat daya dan menjaga stabilitas sistem.

---

## 🛠️ Daftar Komponen (Hardware)

| Komponen | Spesifikasi / Keterangan | Jumlah |
| :--- | :--- | :---: |
| **Mikrokontroler** | Wemos D1 Mini (ESP8266) | 1 |
| **Layar Utama** | OLED 0.96" SSD1306 I2C (128x64, Alamat `0x3C`) | 1 |
| **Layar Animasi** | TFT LCD 1.44" ST7735 SPI (128x128) | 1 |
| **Sensor Input** | Modul Tombol Sentuh Kapasitif TTP223 | 1 |
| **Output Suara** | Active Buzzer (3.3V / 5V) | 1 |
| **Lainnya** | Kabel Jumper, Breadboard / PCB, Kabel Micro-USB | Secukupnya |

---

## 🔌 Skema Wiring (Pengkabelan)

Pastikan seluruh jalur kelistrikan terhubung sesuai dengan definisi pin pada `SmartClock_WemosD1Mini.ino` dan `User_Setup.h` berikut ini:

### 1. OLED SSD1306 (Komunikasi I2C)
| Pin OLED | Pin Wemos D1 Mini | Keterangan |
| :--- | :--- | :--- |
| **VCC** | `3V3` | Daya 3.3V |
| **GND** | `G` (GND) | Ground |
| **SDA** | `D4` (GPIO2) | Jalur Data I2C |
| **SCL** | `D3` (GPIO0) | Jalur Clock I2C |

### 2. TFT ST7735 (Komunikasi SPI)
| Pin TFT | Pin Wemos D1 Mini | Definisi di `User_Setup.h` |
| :--- | :--- | :--- |
| **VCC** | `3V3` | Daya 3.3V |
| **GND** | `G` (GND) | Ground |
| **SDA / MOSI** | `D7` (GPIO13) | `#define TFT_MOSI D7` |
| **SCK / SCLK** | `D5` (GPIO14) | `#define TFT_SCLK D5` |
| **CS** | `D8` (GPIO15) | `#define TFT_CS D8` |
| **DC / RS / A0** | `D2` (GPIO4) | `#define TFT_DC D2` |
| **RST / RES** | `D1` (GPIO5) | `#define TFT_RST D1` |
| **BL / LED** | `3V3` | Lampu Latar (*Backlight*) |

### 3. Sensor Sentuh (TTP223) & Active Buzzer
| Komponen | Pin Modul | Pin Wemos D1 Mini | Definisi di Kode |
| :--- | :--- | :--- | :--- |
| **TTP223** | `VCC` | `3V3` | - |
| **TTP223** | `GND` | `G` (GND) | - |
| **TTP223** | `I/O` (OUT) | `D0` (GPIO16) | `#define TOUCH_PIN D0` |
| **Buzzer** | `+` (Positif) | `D6` (GPIO12) | `#define BUZZER_PIN D6` |
| **Buzzer** | `-` (Negatif) | `G` (GND) | - |

---

## 💻 Tutorial Pembuatan & Instalasi

### Langkah 1: Persiapan Arduino IDE & Board ESP8266
1. Buka **Arduino IDE**.
2. Masuk ke menu **File > Preferences**, lalu tambahkan URL berikut pada kolom *Additional Boards Manager URLs*:
   ```text
   http://arduino.esp8266.com/stable/package_esp8266com_index.json
   ```
3. Buka **Tools > Board > Boards Manager**, cari **esp8266**, dan lakukan instalasi.
4. Pilih board **LOLIN(WEMOS) D1 R2 & mini** pada menu **Tools > Board**.

### Langkah 2: Instalasi Library
Instal library berikut melalui **Sketch > Include Library > Manage Libraries**:
1. **Adafruit GFX Library** (oleh Adafruit)
2. **Adafruit SSD1306** (oleh Adafruit)
3. **TFT_eSPI** (oleh Bodmer)

*(Catatan: Library `ESP8266WiFi`, `ESP8266WebServer`, `Wire`, `EEPROM`, dan `LittleFS` sudah otomatis tersedia bersama paket board ESP8266).*

### Langkah 3: Konfigurasi `User_Setup.h` untuk TFT_eSPI
Library `TFT_eSPI` memerlukan pengaturan pin manual sebelum kode dikompilasi:
1. Buka direktori instalasi library Arduino di komputer Anda (biasanya di `Documents\Arduino\libraries\TFT_eSPI\`).
2. Buka file **`User_Setup.h`** menggunakan editor teks.
3. Ganti atau sesuaikan isinya dengan konfigurasi berikut:

```cpp
#define ST7735_DRIVER

#define TFT_WIDTH  128
#define TFT_HEIGHT 128

#define TFT_MISO -1
#define TFT_MOSI D7
#define TFT_SCLK D5

#define TFT_CS   D8
#define TFT_DC   D2
#define TFT_RST  D1

#define SPI_FREQUENCY  20000000

#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4
#define LOAD_FONT6
#define LOAD_FONT7
#define LOAD_FONT8
#define LOAD_GFXFF
```
*(Tips: Jika tampilan layar TFT tampak terpotong atau memiliki garis noise di tepi, aktifkan salah satu opsi `#define ST7735_GREENTAB128` atau `#define ST7735_REDTAB` di dalam `User_Setup.h`).*

### Langkah 4: Upload File Animasi ke LittleFS
Animasi pada layar TFT membaca file biner `/naruto_rgb565.bin` (resolusi `128x128` piksel, 16 frame, format warna RGB565 tanpa header) dari penyimpanan internal ESP8266.
1. Instal plugin **ESP8266 LittleFS Data Upload** pada Arduino IDE.
2. Buat folder bernama **`data`** di dalam folder proyek sketch `SmartClock_WemosD1Mini`.
3. Letakkan file **`naruto_rgb565.bin`** ke dalam folder `data` tersebut.
4. Pada menu **Tools > Flash Size**, pastikan Anda memilih alokasi memori yang menyediakan ruang **FS** (misalnya: `4MB (FS:2MB OTA:~1019KB)`).
5. Klik **Tools > ESP8266 LittleFS Data Upload** dan tunggu hingga proses unggah selesai.

### Langkah 5: Konfigurasi Wi-Fi & Upload Kode Utama
1. Buka file `SmartClock_WemosD1Mini.ino`.
2. Ubah kredensial Wi-Fi router Anda pada bagian atas kode agar jam dapat terhubung ke internet untuk sinkronisasi NTP:
   ```cpp
   const char* WIFI_SSID = "NAMA_WIFI_ANDA";
   const char* WIFI_PASSWORD = "PASSWORD_WIFI_ANDA";
   ```
3. Hubungkan Wemos D1 Mini ke komputer menggunakan kabel USB, pilih **Port** yang sesuai, lalu klik tombol **Upload**.

---

## 📱 Cara Penggunaan

1. **Menyalakan Perangkat:**
   * Saat pertama kali menyala, buzzer akan berbunyi singkat sebagai indikator *booting*.
   * Layar TFT akan langsung memutar animasi, sedangkan layar OLED akan menampilkan proses sinkronisasi waktu NTP hingga Wi-Fi terhubung.
2. **Mengatur Alarm via Web:**
   * Sentuh dan **tahan sensor sentuh (TTP223) selama 2 detik**. Indikator tulisan `WEB` akan muncul di sudut kanan atas layar OLED.
   * Buka pengaturan Wi-Fi pada smartphone atau laptop Anda, lalu hubungkan ke jaringan Access Point:
     * **SSID:** `BATCOMPUTER`
     * **Password:** `batclock123`
   * Buka browser dan akses alamat **`http://192.168.4.1`**.
   * Atur jam alarm, pilih status (**Aktif** / **Nonaktif**), lalu tekan **Simpan Pengaturan**.
   * Tekan tombol **Matikan Web** di halaman web (atau tahan kembali sensor sentuh selama 2 detik) untuk menutup Access Point.
3. **Mematikan Bunyi Alarm:**
   * Ketika alarm berbunyi pada waktu yang ditentukan (durasi maksimal 60 detik), **sentuh sekali (*tap*) sensor sentuh** untuk langsung menghentikan bunyi buzzer.

---

## 🔧 Troubleshooting Singkat

* **OLED Tidak Menyala:** Periksa kembali jalur `SDA (D4)` dan `SCL (D3)`, serta pastikan alamat I2C modul OLED Anda adalah `0x3C` (beberapa modul menggunakan `0x3D`).
* **Layar TFT Putih Polos:** Pastikan konfigurasi pin di `User_Setup.h` sudah disimpan dengan benar sebelum melakukan *Upload* ulang sketch.
* **Pesan `"File animasi tidak ada"` di TFT:** Pastikan file `naruto_rgb565.bin` berada di dalam folder `data` dan Anda telah menjalankan **ESP8266 LittleFS Data Upload** dengan pengaturan *Flash Size* yang memiliki partisi FS.
* **Waktu Tidak Sinkron:** Pastikan `WIFI_SSID` dan `WIFI_PASSWORD` sudah benar dan router memiliki akses internet aktif.