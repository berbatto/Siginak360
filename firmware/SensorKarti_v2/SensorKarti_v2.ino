/*
 * SIĞINAK 360 — Sensör Kartı (Deneyap Kart v2)
 * ---------------------------------------------
 * Görevleri:
 *   1) "Siginak360" adında bir Wi-Fi ağı açar (internet gerekmez).
 *   2) Telefonlara uygulama arayüzünü sunar:  http://192.168.4.1
 *   3) Sensörleri okur ve  /api/sensors  adresinden JSON olarak verir.
 *   Kamera kartı (Deneyap Kart 1A) bu ağa 192.168.4.2 adresiyle bağlanır.
 *
 * Gerekli kütüphane (Arduino IDE > Kütüphane Yöneticisi):
 *   - "DHT sensor library" (Adafruit)  + istediği "Adafruit Unified Sensor"
 * Kart seçimi: Araçlar > Kart > Deneyap Mikrodenetleyiciler > (kullandığınız Deneyap kart)
 *
 * Arayüz dosyaları (index.html vb.) web_ui.h içine gömülüdür. index.html'i değiştirirseniz
 * proje klasöründe:  python tools/web_ui_olustur.py  komutunu çalıştırıp kartı tekrar yükleyin.
 */

#include <WiFi.h>
#include <WebServer.h>
#include <DHT.h>
#include "web_ui.h"

// ================== AYARLAR ==================
const char* AP_SSID     = "Siginak360";
const char* AP_PASSWORD = "siginak360";        // en az 8 karakter
const char* CAMERA_URL  = "http://192.168.4.2"; // Kamera kartının (1A) adresi

// ---- Pin bağlantıları (kendi devrenize göre değiştirin) ----
// Deneyap kartlarda D0..D15 / A0..A5 isimleri kartın üzerindeki yazılarla aynıdır.
#define PIN_DHT        D4    // DHT11/DHT22 veri ucu
#define DHT_TYPE       DHT11 // DHT22 kullanıyorsanız: DHT22
#define PIN_RAIN       A0    // Yağmur sensörü modülü AO çıkışı
#define PIN_GAS        A1    // MQ-2 / MQ-135 gaz sensörü AO çıkışı
#define PIN_US_TRIG    D1    // HC-SR04 TRIG
#define PIN_US_ECHO    D0    // HC-SR04 ECHO (5V çıkış! gerilim bölücü ile 3.3V'a düşürün)

// ---- Alarm eşikleri (deneyerek ayarlayın) ----
const int  GAS_ALARM_PERCENT  = 40;   // gaz seviyesi bu yüzdenin üstündeyse alarm
const int  RAIN_WET_PERCENT   = 30;   // ıslaklık bu yüzdenin üstündeyse "yağıyor"
const unsigned long GAS_WARMUP_MS = 60000; // MQ sensörü ısınma süresi (ilk 1 dk alarm verilmez)
// ============================================

WebServer server(80);
DHT dht(PIN_DHT, DHT_TYPE);

float lastTemp = NAN, lastHum = NAN;
unsigned long lastDhtRead = 0;

// Birkaç okumanın ortalaması — gürültüyü azaltır
int readAnalogAvg(int pin) {
  long sum = 0;
  for (int i = 0; i < 8; i++) { sum += analogRead(pin); delay(2); }
  return sum / 8;
}

// HC-SR04: cm cinsinden mesafe, ölçüm yoksa -1
float readDistanceCm() {
  digitalWrite(PIN_US_TRIG, LOW);  delayMicroseconds(2);
  digitalWrite(PIN_US_TRIG, HIGH); delayMicroseconds(10);
  digitalWrite(PIN_US_TRIG, LOW);
  unsigned long us = pulseIn(PIN_US_ECHO, HIGH, 30000); // ~5 m zaman aşımı
  if (us == 0) return -1;
  return us / 58.0;
}

String jsonNum(float v, int digits) {
  if (isnan(v) || v < 0) return "null";
  return String(v, digits);
}

void handleSensors() {
  // DHT11 en fazla 1 sn'de bir okunabilir
  if (millis() - lastDhtRead > 2000 || lastDhtRead == 0) {
    float t = dht.readTemperature();
    float h = dht.readHumidity();
    if (!isnan(t)) lastTemp = t;
    if (!isnan(h)) lastHum = h;
    lastDhtRead = millis();
  }

  int rainRaw = readAnalogAvg(PIN_RAIN);
  int rainPct = constrain(map(rainRaw, 4095, 0, 0, 100), 0, 100); // kuru ≈ 4095, ıslak ≈ 0
  bool wet    = rainPct > RAIN_WET_PERCENT;

  int gasRaw  = readAnalogAvg(PIN_GAS);
  int gasPct  = constrain(map(gasRaw, 0, 4095, 0, 100), 0, 100);
  bool gasAlarm = millis() > GAS_WARMUP_MS && gasPct > GAS_ALARM_PERCENT;

  float dist  = readDistanceCm();

  String j = "{";
  j += "\"temperature\":" + jsonNum(lastTemp, 1);
  j += ",\"humidity\":"   + jsonNum(lastHum, 0);
  j += ",\"rain\":{\"raw\":" + String(rainRaw) + ",\"percent\":" + String(rainPct) + ",\"wet\":" + (wet ? "true" : "false") + "}";
  j += ",\"gas\":{\"raw\":"  + String(gasRaw)  + ",\"percent\":" + String(gasPct)  + ",\"alarm\":" + (gasAlarm ? "true" : "false") + "}";
  j += ",\"distance\":" + jsonNum(dist, 1);
  j += ",\"clients\":"  + String(WiFi.softAPgetStationNum());
  j += ",\"uptime\":"   + String(millis() / 1000);
  j += ",\"camera\":\"" + String(CAMERA_URL) + "\"";
  j += "}";

  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", j);
}

// web_ui.h içindeki gzip'li dosyayı gönderir
void sendAsset(const WebAsset& a) {
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Cache-Control", "no-cache");
  server.send_P(200, a.type, (const char*)a.data, a.len);
}

void handleNotFound() {
  String path = server.uri();
  if (path == "/") path = "/index.html";
  for (size_t i = 0; i < WEB_ASSET_COUNT; i++) {
    if (path == WEB_ASSETS[i].path) { sendAsset(WEB_ASSETS[i]); return; }
  }
  // Bilinmeyen adres: ana sayfaya yönlendir
  server.sendHeader("Location", "/", true);
  server.send(302, "text/plain", "");
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_US_TRIG, OUTPUT);
  pinMode(PIN_US_ECHO, INPUT);
  analogReadResolution(12);
  dht.begin();

  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(IPAddress(192, 168, 4, 1), IPAddress(192, 168, 4, 1), IPAddress(255, 255, 255, 0));
  WiFi.softAP(AP_SSID, AP_PASSWORD);
  Serial.print("Wi-Fi agi acildi: "); Serial.println(AP_SSID);
  Serial.print("Arayuz adresi: http://"); Serial.println(WiFi.softAPIP());

  server.on("/api/sensors", HTTP_GET, handleSensors);
  server.onNotFound(handleNotFound);
  server.begin();
}

void loop() {
  server.handleClient();
  delay(2);
}
