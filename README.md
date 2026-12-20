# Siginak360 — Akıllı Sığınak Kontrol Sistemi

**Uygulama:** https://berbatto.github.io/Siginak360/ (Android ve iPhone)

İki Deneyap kartı Wi-Fi ile internete bağlanır, uygulama verileri canlı gösterir.

| Kart | Görev |
|---|---|
| **Deneyap Kart v2** | Sıcaklık, nem, yağmur, mesafe, gaz sensörleri |
| **Deneyap Kart 1A** | Kamera |

```
Deneyap Kart v2 ─┐
                 ├─ Wi-Fi ─► İnternet (broker.hivemq.com) ─► 📱 Uygulama
Deneyap Kart 1A ─┘
```

- Kartlar veri göndermiyorken uygulama **Demo modu** gösterir.
- Kartlar açılıp veri gönderdiği anda kendiliğinden **Canlı** moda geçer.

## Kurulum (bir kere)

1. Arduino IDE'ye Deneyap kart paketini kurun (Tercihler › Ek kart yöneticisi URL'si:
   `https://raw.githubusercontent.com/deneyapkart/deneyapkart-arduino-core/master/package_deneyapkart_index.json`).
2. Kütüphane Yöneticisi'nden **DHT sensor library** (Adafruit) ve **PubSubClient** (Nick O'Leary) kurun.
3. Her iki kart kodunun başındaki **AYARLAR** bölümünde `WIFI_ADI` ve `WIFI_SIFRESI` yerine
   kendi Wi-Fi ağınızın adını ve şifresini yazın (telefonun hotspot'u da olur).
4. `firmware/SensorKarti_v2/SensorKarti_v2.ino` → kart: **Deneyap Kart v2** → Yükle.
5. `firmware/KameraKarti_1A/KameraKarti_1A.ino` → kart: **Deneyap Kart 1A**, **PSRAM: Enabled** → Yükle.
6. Telefonda uygulamayı açın. Ana ekrana eklemek için:
   **iPhone:** Safari › Paylaş › Ana Ekrana Ekle — **Android:** Chrome › ⋮ › Ana ekrana ekle.

Kartlar ve telefon farklı yerlerde olabilir; ikisinin de internete bağlı olması yeterli.

### Sensör bağlantıları (Deneyap Kart v2)

| Sensör | Pin | Not |
|---|---|---|
| DHT11 / DHT22 | `D4` | DHT22 için `DHT_TYPE` değiştirin |
| Yağmur sensörü AO | `A0` | |
| Gaz sensörü AO | `A1` | Çıkış 3.3V'u geçebilir, gerilim bölücü kullanın |
| HC-SR04 TRIG | `D1` | |
| HC-SR04 ECHO | `D0` | 5V verir, gerilim bölücü ile 3.3V'a düşürün |

### Cihaz kodu
Kartlar ve uygulama `xkm3papn` cihaz koduyla eşleşir. Sunucu herkese açık olduğu için kodu
bilen biri verileri görebilir. Değiştirmek isterseniz iki karttaki `CIHAZ_KODU`'nu ve
uygulamadaki **Ayarlar › Cihaz kodu**'nu aynı yeni değere ayarlayın.

## Arayüzü değiştirirseniz
Arayüz v2 kartının içine gömülüdür. `index.html`'i değiştirdikten sonra şunu çalıştırın ve
v2 kartını yeniden yükleyin:

```
python tools/web_ui_olustur.py
```

## Dosyalar
```
index.html, manifest.json, sw.js, icon-*.png   Uygulama (PWA)
firmware/SensorKarti_v2/                        Sensör kartı kodu + gömülü arayüz (web_ui.h)
firmware/KameraKarti_1A/                        Kamera kartı kodu
tools/web_ui_olustur.py                         Arayüzü web_ui.h'a gömen araç
```
