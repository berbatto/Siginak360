/*
 * SIĞINAK 360 — Sensör Kartı (Deneyap Kart v2)
 * ---------------------------------------------
 * Evin/okulun Wi-Fi ağına bağlanır, sensörleri okur ve 2 saniyede bir
 * internetteki MQTT sunucusuna gönderir. Uygulama (berbatto.github.io/Siginak360)
 * bu verileri canlı gösterir.
 *
 * Gerekli kütüphaneler (Arduino IDE > Kütüphane Yöneticisi):
 *   - "DHT sensor library" (Adafruit)
 *   - "PubSubClient" (Nick O'Leary)
 * Kart seçimi: Araçlar > Kart > Deneyap Mikrodenetleyiciler > Deneyap Kart v2
 */

#include <WiFi.h>
#include <WebServer.h>
#include <PubSubClient.h>
#include <DHT.h>
#include "web_ui.h"

// ================== AYARLAR ==================
const char* WIFI_SSID     = "WIFI_ADI";        // <-- Wi-Fi ağınızın adı
const char* WIFI_PASSWORD = "WIFI_SIFRESI";    // <-- Wi-Fi şifreniz
const char* CIHAZ_KODU    = "xkm3papn";        // uygulama ve kamera kartı ile aynı olmalı
const char* MQTT_SERVER   = "broker.hivemq.com";
const int   MQTT_PORT     = 1883;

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
WiFiClient net;
PubSubClient mqtt(net);
String topicSensors;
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

String buildJson() {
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
  j += ",\"rssi\":"     + String(WiFi.RSSI());
  j += ",\"uptime\":"   + String(millis() / 1000);
  j += "}";
  return j;
}

void handleSensors() {
  String j = buildJson();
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

void connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;
  Serial.printf("'%s' agina baglaniliyor", WIFI_SSID);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) { delay(500); Serial.print("."); }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("Wi-Fi baglandi. Yerel adres: http://"); Serial.println(WiFi.localIP());
  } else {
    Serial.println("Wi-Fi baglanamadi. Ad/sifreyi kontrol edin.");
  }
}

void connectMqtt() {
  if (mqtt.connected() || WiFi.status() != WL_CONNECTED) return;
  String id = String("siginak_v2_") + String((uint32_t)ESP.getEfuseMac(), HEX);
  if (mqtt.connect(id.c_str())) Serial.println("MQTT sunucusuna baglandi.");
  else Serial.printf("MQTT baglanamadi (kod %d)\n", mqtt.state());
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_US_TRIG, OUTPUT);
  pinMode(PIN_US_ECHO, INPUT);
  analogReadResolution(12);
  dht.begin();

  topicSensors = String("siginak360/") + CIHAZ_KODU + "/sensors";
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  connectWiFi();
  mqtt.setServer(MQTT_SERVER, MQTT_PORT);
  mqtt.setBufferSize(512);

  server.on("/api/sensors", HTTP_GET, handleSensors);
  server.onNotFound(handleNotFound);
  server.begin();
}

void loop() {
  static unsigned long lastSend = 0, lastTry = 0;
  if (millis() - lastTry > 5000 && (WiFi.status() != WL_CONNECTED || !mqtt.connected())) {
    lastTry = millis();
    connectWiFi();
    connectMqtt();
  }
  mqtt.loop();
  server.handleClient();

  if (millis() - lastSend > 2000) {
    lastSend = millis();
    if (mqtt.connected()) mqtt.publish(topicSensors.c_str(), buildJson().c_str());
  }
  delay(2);
}
