/*
 * SIĞINAK 360 — Kamera Kartı (Deneyap Kart 1A)
 * --------------------------------------------
 * Wi-Fi ağına bağlanır. Uygulamada "Canlı Görüntü"ye basılınca kamera
 * görüntülerini internetteki MQTT sunucusu üzerinden uygulamaya gönderir.
 * Aynı ağdayken  http://<kartın IP'si>/capture  adresinden de fotoğraf alınabilir.
 *
 * Gerekli kütüphane: "PubSubClient" (Nick O'Leary)
 * Kart seçimi: Araçlar > Kart > Deneyap Mikrodenetleyiciler > Deneyap Kart 1A
 * Araçlar > PSRAM: "Enabled" olmalıdır.
 */

#include <WiFi.h>
#include "esp_camera.h"
#include "esp_http_server.h"
#include <PubSubClient.h>

// ================== AYARLAR ==================
const char* WIFI_SSID     = "WIFI_ADI";        // <-- Wi-Fi ağınızın adı
const char* WIFI_PASSWORD = "WIFI_SIFRESI";    // <-- Wi-Fi şifreniz
const char* CIHAZ_KODU    = "xkm3papn";        // uygulama ve sensör kartı ile aynı olmalı
const char* MQTT_SERVER   = "broker.hivemq.com";
const int   MQTT_PORT     = 1883;
const unsigned long FRAME_MS = 250;            // görüntü aralığı (~4 kare/sn)
// ============================================

#ifndef CAMD2
#error "Kamera pinleri bulunamadi. Araclar > Kart menusunden 'Deneyap Kart 1A' secin."
#endif

WiFiClient net;
PubSubClient mqtt(net);
String topicCamera, topicCmd;
unsigned long camRequestedAt = 0;   // uygulama en son ne zaman "on" dedi

httpd_handle_t mainHttpd = NULL;
httpd_handle_t streamHttpd = NULL;

#define PART_BOUNDARY "siginakframe"
static const char* STREAM_CONTENT_TYPE = "multipart/x-mixed-replace;boundary=" PART_BOUNDARY;
static const char* STREAM_BOUNDARY = "\r\n--" PART_BOUNDARY "\r\n";
static const char* STREAM_PART = "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n";

bool initCamera() {
  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer   = LEDC_TIMER_0;
  // Deneyap Kart 1A kamera konnektörü pinleri (Deneyap kart paketinde tanımlı)
  config.pin_d0 = CAMD2;
  config.pin_d1 = CAMD3;
  config.pin_d2 = CAMD4;
  config.pin_d3 = CAMD5;
  config.pin_d4 = CAMD6;
  config.pin_d5 = CAMD7;
  config.pin_d6 = CAMD8;
  config.pin_d7 = CAMD9;
  config.pin_xclk  = CAMXC;
  config.pin_pclk  = CAMPC;
  config.pin_vsync = CAMV;
  config.pin_href  = CAMH;
  config.pin_sccb_sda = CAMSD;
  config.pin_sccb_scl = CAMSC;
  config.pin_pwdn  = -1;
  config.pin_reset = -1;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;
  config.grab_mode    = CAMERA_GRAB_LATEST;

  if (psramFound()) {
    config.frame_size   = FRAMESIZE_QVGA;  // 320x240 — internet üzerinden akıcı olsun diye
    config.jpeg_quality = 12;              // 10-63 (düşük = daha kaliteli)
    config.fb_count     = 2;
    config.fb_location  = CAMERA_FB_IN_PSRAM;
  } else {
    config.frame_size   = FRAMESIZE_QVGA;
    config.jpeg_quality = 15;
    config.fb_count     = 1;
    config.fb_location  = CAMERA_FB_IN_DRAM;
  }

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Kamera baslatilamadi: 0x%x\n", err);
    return false;
  }
  return true;
}

static void addCors(httpd_req_t* req) {
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
}

static esp_err_t captureHandler(httpd_req_t* req) {
  camera_fb_t* fb = esp_camera_fb_get();
  if (!fb) { httpd_resp_send_500(req); return ESP_FAIL; }
  httpd_resp_set_type(req, "image/jpeg");
  addCors(req);
  esp_err_t res = httpd_resp_send(req, (const char*)fb->buf, fb->len);
  esp_camera_fb_return(fb);
  return res;
}

static esp_err_t statusHandler(httpd_req_t* req) {
  char json[96];
  snprintf(json, sizeof(json), "{\"camera\":true,\"rssi\":%d,\"uptime\":%lu}", WiFi.RSSI(), millis() / 1000);
  httpd_resp_set_type(req, "application/json");
  addCors(req);
  return httpd_resp_send(req, json, strlen(json));
}

static esp_err_t streamHandler(httpd_req_t* req) {
  char partBuf[64];
  esp_err_t res = httpd_resp_set_type(req, STREAM_CONTENT_TYPE);
  if (res != ESP_OK) return res;
  addCors(req);

  while (true) {
    camera_fb_t* fb = esp_camera_fb_get();
    if (!fb) { res = ESP_FAIL; break; }
    size_t hlen = snprintf(partBuf, sizeof(partBuf), STREAM_PART, fb->len);
    res = httpd_resp_send_chunk(req, STREAM_BOUNDARY, strlen(STREAM_BOUNDARY));
    if (res == ESP_OK) res = httpd_resp_send_chunk(req, partBuf, hlen);
    if (res == ESP_OK) res = httpd_resp_send_chunk(req, (const char*)fb->buf, fb->len);
    esp_camera_fb_return(fb);
    if (res != ESP_OK) break;   // telefon bağlantıyı kapattı
  }
  return res;
}

void startServers() {
  httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
  cfg.server_port = 80;
  httpd_uri_t captureUri = { "/capture", HTTP_GET, captureHandler, NULL };
  httpd_uri_t statusUri  = { "/status",  HTTP_GET, statusHandler,  NULL };
  if (httpd_start(&mainHttpd, &cfg) == ESP_OK) {
    httpd_register_uri_handler(mainHttpd, &captureUri);
    httpd_register_uri_handler(mainHttpd, &statusUri);
  }

  // Canlı yayın ayrı portta çalışır; böylece yayın açıkken /capture da yanıt verir
  cfg.server_port = 81;
  cfg.ctrl_port += 1;
  httpd_uri_t streamUri = { "/stream", HTTP_GET, streamHandler, NULL };
  if (httpd_start(&streamHttpd, &cfg) == ESP_OK) {
    httpd_register_uri_handler(streamHttpd, &streamUri);
  }
}

void connectWiFi() {
  Serial.printf("'%s' agina baglaniliyor", WIFI_SSID);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("Baglandi. Yerel adres: http://"); Serial.println(WiFi.localIP());
  } else {
    Serial.println("Baglanamadi. Wi-Fi adi/sifresini kontrol edin. Tekrar denenecek.");
  }
}

void onMqttMessage(char* topic, byte* payload, unsigned int len) {
  if (len >= 2 && payload[0] == 'o' && payload[1] == 'n') camRequestedAt = millis();
  else camRequestedAt = 0;   // "off"
}

void connectMqtt() {
  if (mqtt.connected() || WiFi.status() != WL_CONNECTED) return;
  String id = String("siginak_1a_") + String((uint32_t)ESP.getEfuseMac(), HEX);
  if (mqtt.connect(id.c_str())) {
    mqtt.subscribe(topicCmd.c_str());
    Serial.println("MQTT sunucusuna baglandi.");
  } else {
    Serial.printf("MQTT baglanamadi (kod %d)\n", mqtt.state());
  }
}

void sendFrame() {
  camera_fb_t* fb = esp_camera_fb_get();
  if (!fb) return;
  // Büyük veriyi parça parça gönder (tampon bellek sınırına takılmaz)
  if (mqtt.beginPublish(topicCamera.c_str(), fb->len, false)) {
    size_t sent = 0;
    while (sent < fb->len) {
      size_t n = min((size_t)1024, fb->len - sent);
      mqtt.write(fb->buf + sent, n);
      sent += n;
    }
    mqtt.endPublish();
  }
  esp_camera_fb_return(fb);
}

void setup() {
  Serial.begin(115200);
  if (!initCamera()) {
    Serial.println("Kamera kablosunu kontrol edin. 5 sn sonra yeniden baslatiliyor.");
    delay(5000);
    ESP.restart();
  }

  topicCamera = String("siginak360/") + CIHAZ_KODU + "/camera";
  topicCmd    = topicCamera + "/cmd";

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);              // görüntü takılmasın diye Wi-Fi uyku modu kapalı
  WiFi.setAutoReconnect(true);
  connectWiFi();
  mqtt.setServer(MQTT_SERVER, MQTT_PORT);
  mqtt.setCallback(onMqttMessage);
  mqtt.setKeepAlive(30);
  startServers();
}

void loop() {
  static unsigned long lastTry = 0, lastFrame = 0;
  if (millis() - lastTry > 5000 && (WiFi.status() != WL_CONNECTED || !mqtt.connected())) {
    lastTry = millis();
    if (WiFi.status() != WL_CONNECTED) connectWiFi();
    connectMqtt();
  }
  mqtt.loop();

  // Uygulama son 20 sn içinde "on" dediyse görüntü gönder
  bool wanted = camRequestedAt && millis() - camRequestedAt < 20000;
  if (wanted && mqtt.connected() && millis() - lastFrame > FRAME_MS) {
    lastFrame = millis();
    sendFrame();
  }
  delay(5);
}
