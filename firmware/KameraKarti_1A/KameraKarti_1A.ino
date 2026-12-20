/*
 * SIĞINAK 360 — Kamera Kartı (Deneyap Kart 1A)
 * --------------------------------------------
 * Sensör kartının (Deneyap Kart v2) açtığı "Siginak360" Wi-Fi ağına bağlanır
 * ve sabit 192.168.4.2 adresinden görüntü yayınlar:
 *   http://192.168.4.2/capture      -> tek fotoğraf (JPEG)
 *   http://192.168.4.2:81/stream    -> canlı yayın (MJPEG)
 * Uygulama arayüzü bu adresleri otomatik kullanır; ayrıca bir şey yapmanız gerekmez.
 *
 * Kart seçimi: Araçlar > Kart > Deneyap Mikrodenetleyiciler > Deneyap Kart 1A
 * Deneyap Kart 1A'da PSRAM vardır; Araçlar > PSRAM: "Enabled" olmalıdır.
 * Önce SensorKarti_v2 açık olmalı (Wi-Fi ağını o açar).
 */

#include <WiFi.h>
#include "esp_camera.h"
#include "esp_http_server.h"

// ================== AYARLAR ==================
const char* WIFI_SSID     = "Siginak360";   // SensorKarti_v2 ile aynı olmalı
const char* WIFI_PASSWORD = "siginak360";
IPAddress LOCAL_IP(192, 168, 4, 2);          // SensorKarti_v2'deki CAMERA_URL ile aynı olmalı
IPAddress GATEWAY(192, 168, 4, 1);
IPAddress SUBNET(255, 255, 255, 0);
// ============================================

#ifndef CAMD2
#error "Kamera pinleri bulunamadi. Araclar > Kart menusunden 'Deneyap Kart 1A' secin."
#endif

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
    config.frame_size   = FRAMESIZE_VGA;   // 640x480 — telefonda akıcı yayın için iyi denge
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
    Serial.print("Baglandi. Kamera adresi: http://"); Serial.println(WiFi.localIP());
  } else {
    Serial.println("Baglanamadi. SensorKarti_v2 acik mi? Tekrar denenecek.");
  }
}

void setup() {
  Serial.begin(115200);
  if (!initCamera()) {
    Serial.println("Kamera kablosunu kontrol edin. 5 sn sonra yeniden baslatiliyor.");
    delay(5000);
    ESP.restart();
  }

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);              // yayın takılmasın diye Wi-Fi uyku modu kapalı
  WiFi.config(LOCAL_IP, GATEWAY, SUBNET);
  WiFi.setAutoReconnect(true);
  connectWiFi();
  startServers();
}

void loop() {
  // Sensör kartı kapanıp açılırsa ağa yeniden bağlan
  static unsigned long lastCheck = 0;
  if (millis() - lastCheck > 10000) {
    lastCheck = millis();
    if (WiFi.status() != WL_CONNECTED) {
      WiFi.disconnect();
      connectWiFi();
    }
  }
  delay(100);
}
