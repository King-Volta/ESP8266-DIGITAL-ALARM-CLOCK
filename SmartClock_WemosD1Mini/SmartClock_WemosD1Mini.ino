/*
  SMART CLOCK - Wemos D1 mini (ESP8266)

  OLED SSD1306 I2C : SDA=D4, SCL=D3
  TFT ST7735      : MOSI=D7, SCLK=D5, CS=D8, DC/RS=D2, RST=D1
  TTP223 OUT      : D0 (active HIGH)
  Active buzzer   : D6

  Kontrol tombol sentuh:
  - Tap saat alarm berbunyi      : matikan alarm (langsung saat disentuh)
  - Tahan 2 detik                : nyalakan / matikan web setup (toggle)

  Web setup juga bisa dimatikan dari tombol "Matikan Web" di halaman web,
  dan mati otomatis setelah WEB_TIMEOUT_MS tanpa aktivitas.

  Animasi TFT dibaca dari LittleFS: /naruto_rgb565.bin
  (16 frame, 128x128, RGB565). Animasi berjalan non-blocking,
  satu frame per putaran loop(), agar tombol tetap responsif.

  Catatan:
  - Sesuaikan ukuran/offset ST7735 di User_Setup.h TFT_eSPI dengan modul TFT.
*/

#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <time.h>
#include <Wire.h>
#include <EEPROM.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <TFT_eSPI.h>
#include <LittleFS.h>

// ================= WIFI RUMAH UNTUK NTP =================
const char* WIFI_SSID = "INPUT_NAMA_WIFI";
const char* WIFI_PASSWORD = "INPUT_NAMA_PASSWORD";

// ================= ACCESS POINT WEB SETUP =================
const char* AP_SSID = "BUAT_NAMA_AP_BEBAS";
const char* AP_PASSWORD = "ATUR_PASSWORD_BEBAS";  // minimal 8 karakter

ESP8266WebServer server(80);

bool webActive = false;
bool webStopPending = false;
unsigned long webStopRequestedAt = 0;
unsigned long webLastActivity = 0;

// Web setup mati otomatis jika tidak ada request selama waktu ini.
// Isi 0 untuk menonaktifkan timeout.
const unsigned long WEB_TIMEOUT_MS = 10UL * 60UL * 1000UL;  // 10 menit
const unsigned long WEB_STOP_DELAY_MS = 500UL;  // beri waktu respons terkirim

// ================= PIN =================
#define TOUCH_PIN D0
#define BUZZER_PIN D6

// ================= OLED =================
#define OLED_WIDTH 128
#define OLED_HEIGHT 64
#define OLED_ADDRESS 0x3C

Adafruit_SSD1306 oled(OLED_WIDTH, OLED_HEIGHT, &Wire, -1);

// ================= TFT / ANIMASI =================
TFT_eSPI tft = TFT_eSPI();

const uint8_t FRAME_COUNT = 16;
const uint16_t IMAGE_WIDTH = 128;
const uint16_t IMAGE_HEIGHT = 128;
const uint16_t FRAME_DELAY_MS = 90;

const int16_t SPRITE_X = 0;
const int16_t SPRITE_Y = 0;

File animFile;
bool animReady = false;
uint8_t currentFrame = 0;
unsigned long lastFrameAt = 0;
uint16_t lineBuffer[IMAGE_WIDTH];

// ================= ALARM DAN EEPROM =================
struct AlarmSettings {
  uint32_t magic;
  uint8_t hour;
  uint8_t minute;
  uint8_t enabled;
};

const uint32_t EEPROM_MAGIC = 0xBADC10C;
const size_t EEPROM_SIZE = 64;

AlarmSettings alarmSettings;

bool alarmRinging = false;
bool alarmAlreadyTriggered = false;
unsigned long alarmStartMillis = 0;

const unsigned long ALARM_DURATION_MS = 60000UL;  // 60 detik

// ================= TOUCH GESTURE =================
const unsigned long TOUCH_DEBOUNCE_MS = 40;
const unsigned long LONG_PRESS_MS = 2000;

bool lastRawTouch = false;
bool stableTouch = false;
bool longPressHandled = false;
unsigned long touchChangedAt = 0;
unsigned long touchStartedAt = 0;

// ================= WAKTU =================
int lastAlarmDay = -1;
int lastAlarmYear = -1;
unsigned long lastOledUpdate = 0;

// --------------------------------------------------
// EEPROM
// --------------------------------------------------
void loadAlarmSettings() {
  EEPROM.begin(EEPROM_SIZE);
  EEPROM.get(0, alarmSettings);

  if (alarmSettings.magic != EEPROM_MAGIC ||
      alarmSettings.hour > 23 ||
      alarmSettings.minute > 59) {
    alarmSettings.magic = EEPROM_MAGIC;
    alarmSettings.hour = 6;
    alarmSettings.minute = 30;
    alarmSettings.enabled = 1;
    EEPROM.put(0, alarmSettings);
    EEPROM.commit();
  }
}

void saveAlarmSettings() {
  alarmSettings.magic = EEPROM_MAGIC;
  EEPROM.put(0, alarmSettings);
  EEPROM.commit();
}

// --------------------------------------------------
// BUZZER / ALARM
// --------------------------------------------------
void stopAlarm() {
  alarmRinging = false;
  digitalWrite(BUZZER_PIN, LOW);
  Serial.println(F("BUZZER OFF"));
}

void startAlarm() {
  if (alarmRinging) return;

  alarmRinging = true;
  alarmStartMillis = millis();
  digitalWrite(BUZZER_PIN, HIGH);

  Serial.println(F("ALARM AKTIF - BUZZER ON"));
}

void updateAlarm() {
  if (!alarmRinging) return;

  digitalWrite(BUZZER_PIN, HIGH);

  if (millis() - alarmStartMillis >= ALARM_DURATION_MS) {
    stopAlarm();
    Serial.println(F("Alarm berhenti otomatis."));
  }
}

// --------------------------------------------------
// WEB SETUP ON / OFF
// --------------------------------------------------
void startWebSetup() {
  if (webActive) return;

  WiFi.mode(WIFI_AP_STA);
  bool apStarted = WiFi.softAP(AP_SSID, AP_PASSWORD);

  Serial.println();
  if (!apStarted) {
    Serial.println(F("Gagal mengaktifkan Access Point."));
    WiFi.mode(WIFI_STA);
    return;
  }

  server.begin();
  webActive = true;
  webStopPending = false;
  webLastActivity = millis();

  Serial.println(F("Web setup AKTIF."));
  Serial.print(F("SSID: "));
  Serial.println(AP_SSID);
  Serial.print(F("Alamat web: http://"));
  Serial.println(WiFi.softAPIP());
}

void stopWebSetup() {
  if (!webActive) return;

  server.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);  // tetap terhubung ke router untuk NTP

  webActive = false;
  webStopPending = false;

  Serial.println(F("Web setup DIMATIKAN."));
}

void updateWeb() {
  if (!webActive) return;

  server.handleClient();

  if (webStopPending) {
    if (millis() - webStopRequestedAt >= WEB_STOP_DELAY_MS) {
      stopWebSetup();
    }
    return;
  }

  if (WEB_TIMEOUT_MS > 0 && millis() - webLastActivity >= WEB_TIMEOUT_MS) {
    Serial.println(F("Web setup timeout."));
    stopWebSetup();
  }
}

// --------------------------------------------------
// TOUCH
// --------------------------------------------------
void updateTouch() {
  bool rawTouch = (digitalRead(TOUCH_PIN) == HIGH);

  if (rawTouch != lastRawTouch) {
    lastRawTouch = rawTouch;
    touchChangedAt = millis();
  }

  if (millis() - touchChangedAt < TOUCH_DEBOUNCE_MS) {
    return;
  }

  if (rawTouch != stableTouch) {
    stableTouch = rawTouch;

    if (stableTouch) {
      touchStartedAt = millis();
      longPressHandled = false;

      // Sentuhan saat alarm berbunyi langsung mematikan alarm.
      if (alarmRinging) {
        stopAlarm();
        longPressHandled = true;  // jangan lanjut jadi long press
        Serial.println(F("Alarm dihentikan melalui touch."));
      }
    }
  }

  // Tahan 2 detik: toggle web setup.
  if (stableTouch && !longPressHandled &&
      millis() - touchStartedAt >= LONG_PRESS_MS) {
    longPressHandled = true;

    if (webActive) {
      stopWebSetup();
    } else {
      startWebSetup();
    }
  }
}

// --------------------------------------------------
// OLED
// --------------------------------------------------
void updateOLED(const tm &timeInfo, bool timeValid) {
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);

  if (!timeValid) {
    oled.setTextSize(1);
    oled.setCursor(0, 0);
    oled.println(F("SMART CLOCK"));
    oled.println();
    oled.println(F("Menunggu sinkronisasi"));
    oled.println(F("waktu NTP..."));
    if (webActive) {
      oled.println();
      oled.println(F("WEB SETUP: ON"));
    }
    oled.display();
    return;
  }

  oled.setTextSize(1);
  oled.setCursor(0, 0);
  oled.printf("%02d/%02d/%04d",
              timeInfo.tm_mday,
              timeInfo.tm_mon + 1,
              timeInfo.tm_year + 1900);

  if (webActive) {
    oled.setCursor(104, 0);
    oled.print(F("WEB"));
  }

  oled.setTextSize(2);
  oled.setCursor(8, 17);
  oled.printf("%02d:%02d:%02d",
              timeInfo.tm_hour,
              timeInfo.tm_min,
              timeInfo.tm_sec);

  oled.setTextSize(1);
  oled.setCursor(0, 44);
  oled.printf("Alarm: %02d:%02d",
              alarmSettings.hour,
              alarmSettings.minute);

  oled.setCursor(0, 56);
  if (alarmRinging) {
    oled.print(F("ALARM! Tap utk stop"));
  } else if (alarmSettings.enabled) {
    oled.print(F("Alarm: ON"));
  } else {
    oled.print(F("Alarm: OFF"));
  }

  oled.display();
}

// --------------------------------------------------
// WEB PAGE
// --------------------------------------------------
String makeWebPage() {
  String page;
  page.reserve(2600);

  page += F(
    "<!DOCTYPE html><html lang='id'><head>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<meta charset='UTF-8'><title>Batcomputer Clock</title>"
    "<style>"
    "body{font-family:Arial;background:#101827;color:#e8edf5;"
    "max-width:440px;margin:30px auto;padding:18px}"
    ".panel{background:#1d293b;padding:22px;border-radius:14px}"
    "h2{margin-top:0;color:#8db8ff}"
    "label{display:block;margin:15px 0 6px}"
    "input{box-sizing:border-box;width:100%;padding:12px;font-size:18px;"
    "border:0;border-radius:7px;background:#edf2f7}"
    "button{width:100%;padding:13px;margin-top:16px;border:0;"
    "border-radius:8px;background:#3978d5;color:white;font-size:16px}"
    ".secondary{background:#526174}.danger{background:#b4413c}"
    ".status{color:#a9c7f5}"
    "</style></head><body><div class='panel'>"
    "<h2>BATCOMPUTER</h2>"
    "<p class='status'>Pengaturan Smart Clock</p>"
    "<form action='/save' method='POST'>"
    "<label>Jam alarm</label><input type='time' name='alarm' required value='"
  );

  char timeValue[6];
  snprintf(timeValue, sizeof(timeValue), "%02u:%02u",
           alarmSettings.hour, alarmSettings.minute);
  page += timeValue;

  page += F(
    "'>"
    "<label>Status alarm</label><select name='enabled' "
    "style='width:100%;padding:12px;font-size:16px;border-radius:7px'>"
  );

  if (alarmSettings.enabled) {
    page += F("<option value='1' selected>Aktif</option>"
              "<option value='0'>Nonaktif</option>");
  } else {
    page += F("<option value='1'>Aktif</option>"
              "<option value='0' selected>Nonaktif</option>");
  }

  page += F(
    "</select><button type='submit'>Simpan Pengaturan</button>"
    "</form>"
    "<form action='/stop' method='POST'>"
    "<button class='secondary' type='submit'>Hentikan Alarm</button>"
    "</form>"
    "<form action='/weboff' method='POST' "
    "onsubmit=\"return confirm('Matikan web setup? Nyalakan lagi dengan "
    "menahan tombol sentuh 2 detik.')\">"
    "<button class='danger' type='submit'>Matikan Web</button>"
    "</form>"
    "<p style='font-size:12px;color:#aab5c5'>"
    "Pengaturan tersimpan di memori ESP8266. Web setup mati otomatis "
    "setelah 10 menit tanpa aktivitas.</p>"
    "</div></body></html>"
  );

  return page;
}

void handleRoot() {
  webLastActivity = millis();
  server.send(200, "text/html; charset=utf-8", makeWebPage());
}

void handleSave() {
  webLastActivity = millis();

  if (!server.hasArg("alarm")) {
    server.send(400, "text/plain", "Data jam alarm tidak ditemukan.");
    return;
  }

  String alarmTime = server.arg("alarm");
  int separator = alarmTime.indexOf(':');

  if (separator < 0) {
    server.send(400, "text/plain", "Format waktu tidak valid.");
    return;
  }

  int newHour = alarmTime.substring(0, separator).toInt();
  int newMinute = alarmTime.substring(separator + 1).toInt();

  if (newHour < 0 || newHour > 23 ||
      newMinute < 0 || newMinute > 59) {
    server.send(400, "text/plain", "Nilai waktu di luar rentang.");
    return;
  }

  alarmSettings.hour = (uint8_t)newHour;
  alarmSettings.minute = (uint8_t)newMinute;
  alarmSettings.enabled = server.arg("enabled") == "1" ? 1 : 0;

  saveAlarmSettings();

  // Agar alarm dengan waktu baru tetap dapat diuji pada hari yang sama.
  alarmAlreadyTriggered = false;

  server.sendHeader("Location", "/");
  server.send(303, "text/plain", "Pengaturan disimpan.");
}

void handleStop() {
  webLastActivity = millis();
  stopAlarm();
  server.sendHeader("Location", "/");
  server.send(303, "text/plain", "Alarm dihentikan.");
}

void handleWebOff() {
  server.send(200, "text/html; charset=utf-8", F(
    "<!DOCTYPE html><html lang='id'><head>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<meta charset='UTF-8'><title>Web Dimatikan</title></head>"
    "<body style='font-family:Arial;background:#101827;color:#e8edf5;"
    "max-width:440px;margin:30px auto;padding:18px'>"
    "<h2 style='color:#8db8ff'>Web setup dimatikan</h2>"
    "<p>Access Point BATCOMPUTER akan dimatikan.</p>"
    "<p>Untuk menyalakan lagi, tahan tombol sentuh selama 2 detik.</p>"
    "</body></html>"
  ));

  // Jangan matikan langsung: beri waktu agar halaman ini terkirim.
  webStopPending = true;
  webStopRequestedAt = millis();
}

void setupWebRoutes() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.on("/stop", HTTP_POST, handleStop);
  server.on("/weboff", HTTP_POST, handleWebOff);

  server.onNotFound([]() {
    server.sendHeader("Location", "/");
    server.send(302, "text/plain", "");
  });
  // server.begin() baru dipanggil di startWebSetup().
}

// --------------------------------------------------
// ANIMASI TFT (NON-BLOCKING)
// --------------------------------------------------
void drawFrame(uint8_t frameIndex) {
  const uint32_t frameBytes = IMAGE_WIDTH * IMAGE_HEIGHT * 2UL;
  if (!animFile.seek((uint32_t)frameIndex * frameBytes, SeekSet)) return;

  for (uint16_t row = 0; row < IMAGE_HEIGHT; row++) {
    size_t bytesRead = animFile.read((uint8_t*)lineBuffer, IMAGE_WIDTH * 2);
    if (bytesRead != IMAGE_WIDTH * 2) return;

    tft.pushImage(SPRITE_X, SPRITE_Y + row, IMAGE_WIDTH, 1, lineBuffer);
  }
}

void updateAnimation() {
  if (!animReady) return;
  if (millis() - lastFrameAt < FRAME_DELAY_MS) return;
  lastFrameAt = millis();

  drawFrame(currentFrame);
  currentFrame = (currentFrame + 1) % FRAME_COUNT;
}

// --------------------------------------------------
// SETUP
// --------------------------------------------------
void setup() {
  Serial.begin(115200);

  pinMode(TOUCH_PIN, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, HIGH);  // bunyi singkat saat boot

  loadAlarmSettings();

  // OLED I2C: SDA=D4, SCL=D3
  Wire.begin(D4, D3);

  if (!oled.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS)) {
    Serial.println(F("OLED tidak ditemukan. Periksa kabel/alamat I2C."));
  } else {
    oled.clearDisplay();
    oled.setTextColor(SSD1306_WHITE);
    oled.setTextSize(1);
    oled.setCursor(0, 0);
    oled.println(F("SMART CLOCK"));
    oled.println(F("Starting..."));
    oled.display();
  }

  // TFT + file animasi (dibuka sekali saja).
  tft.init();
  tft.setRotation(0);  // Ubah sesuai orientasi TFT
  tft.setSwapBytes(true);
  tft.fillScreen(TFT_BLACK);

  if (!LittleFS.begin()) {
    Serial.println(F("LittleFS gagal dimount"));
    tft.setTextColor(TFT_RED, TFT_WHITE);
    tft.drawString("LittleFS error", 5, 5, 2);
  } else {
    animFile = LittleFS.open("/naruto_rgb565.bin", "r");
    animReady = (bool)animFile;

    if (!animReady) {
      Serial.println(F("File animasi tidak ditemukan"));
      tft.setTextColor(TFT_RED, TFT_WHITE);
      tft.drawString("File animasi tidak ada", 5, 5, 2);
    }
  }
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);  // akhir bunyi boot

  // Wi-Fi router untuk sinkronisasi NTP.
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  Serial.print(F("Menghubungkan ke Wi-Fi"));
  unsigned long wifiStart = millis();

  while (WiFi.status() != WL_CONNECTED &&
         millis() - wifiStart < 15000UL) {
    delay(250);
    Serial.print('.');
  }

  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print(F("Wi-Fi terhubung. IP: "));
    Serial.println(WiFi.localIP());
  } else {
    Serial.println(F("Wi-Fi router belum terhubung."));
    Serial.println(F("NTP akan sinkron otomatis setelah terhubung."));
  }

  // WIB = UTC+7. Aman dipanggil walau Wi-Fi belum terhubung.
  configTime(7 * 3600, 0, "pool.ntp.org", "time.google.com");

  setupWebRoutes();
  Serial.println(F("Tahan tombol sentuh 2 detik untuk web setup."));
}

// --------------------------------------------------
// LOOP
// --------------------------------------------------
void loop() {
  updateWeb();
  updateTouch();
  updateAlarm();

  time_t now = time(nullptr);
  bool timeValid = (now > 100000);

  if (timeValid) {
    tm timeInfo;
    localtime_r(&now, &timeInfo);

    // Pemicu alarm satu kali per hari.
    if (timeInfo.tm_yday != lastAlarmDay ||
        timeInfo.tm_year != lastAlarmYear) {
      alarmAlreadyTriggered = false;
      lastAlarmDay = timeInfo.tm_yday;
      lastAlarmYear = timeInfo.tm_year;
    }

    if (alarmSettings.enabled &&
        !alarmAlreadyTriggered &&
        timeInfo.tm_hour == alarmSettings.hour &&
        timeInfo.tm_min == alarmSettings.minute) {
      alarmAlreadyTriggered = true;
      startAlarm();
    }

    if (millis() - lastOledUpdate >= 200UL) {
      lastOledUpdate = millis();
      updateOLED(timeInfo, true);
    }
  } else {
    if (millis() - lastOledUpdate >= 1000UL) {
      lastOledUpdate = millis();
      tm emptyTime = {};
      updateOLED(emptyTime, false);
    }
  }

  updateAnimation();
  yield();
}
