# Siginak360 — Akıllı Sığınak Kontrol Sistemi

İki Deneyap kartını tek uygulamada birleştiren, **Android ve iPhone'da** çalışan sığınak izleme sistemi.

| Kart | Görev | Adres |
|---|---|---|
| **Deneyap Kart v2** | Sıcaklık, nem, yağmur, mesafe, gaz sensörleri + Wi-Fi ağı + uygulama arayüzü | `http://192.168.4.1` |
| **Deneyap Kart 1A** | Kamera (canlı yayın ve fotoğraf) | `http://192.168.4.2` |

```
 📱 Telefon (Android / iPhone)
        │  Wi-Fi: "Siginak360"
        ▼
 Deneyap Kart v2  ── arayüz + /api/sensors ──►  🌡️💧🌧️📏☁️
   192.168.4.1
        │  aynı Wi-Fi ağı
        ▼
 Deneyap Kart 1A  ── /capture, :81/stream ──►  📷
   192.168.4.2
```

Sistem **internet gerektirmez**: v2 kartı kendi Wi-Fi ağını açar. Elektrik ve internet
kesilse de sığınak içinde çalışır.

## Neden Bluetooth değil de Wi-Fi?
- iPhone'daki tarayıcılar (Safari dahil) **Web Bluetooth desteklemez**. Yani Bluetooth ile
  kurulan bir web uygulaması iPhone'da hiç çalışmaz.
- Bluetooth canlı kamera görüntüsü taşıyamayacak kadar yavaştır.
- Wi-Fi ile iki kart aynı ağda olur ve telefon ikisini de aynı ekranda gösterir.

## Kurulum

### 1) Arduino IDE
1. Arduino IDE'de Deneyap kart paketini kurun (Tercihler › Ek kart yöneticisi URL'si:
   `https://raw.githubusercontent.com/deneyapkart/deneyapkart-arduino-core/master/package_deneyapkart_index.json`).
2. Kütüphane Yöneticisi'nden **DHT sensor library** (Adafruit) kütüphanesini kurun.

### 2) Sensör kartı (Deneyap Kart v2)
`firmware/SensorKarti_v2/SensorKarti_v2.ino` dosyasını açın, kartınızı seçin ve yükleyin.

| Sensör | Kart pini | Not |
|---|---|---|
| DHT11 / DHT22 (sıcaklık-nem) | `D4` | DHT22 için kodda `DHT_TYPE` değiştirin |
| Yağmur sensörü AO | `A0` | |
| Gaz sensörü (MQ-2 / MQ-135) AO | `A1` | 5V ile beslenir. AO çıkışı 3.3V'u geçebilir, **gerilim bölücü** kullanın |
| HC-SR04 TRIG | `D1` | |
| HC-SR04 ECHO | `D0` | ECHO 5V verir, **gerilim bölücü** (ör. 1k + 2k) ile 3.3V'a düşürün |

Pinler ve alarm eşikleri dosyanın başındaki **AYARLAR** bölümünden değiştirilebilir.

### 3) Kamera kartı (Deneyap Kart 1A)
`firmware/KameraKarti_1A/KameraKarti_1A.ino` dosyasını açın. Kart olarak **Deneyap Kart 1A**
seçin, **PSRAM: Enabled** yapın ve yükleyin. Kart, v2'nin ağına kendiliğinden bağlanır.

> Derleme sırasında `pin_sccb_sda` hatası alırsanız Deneyap paketiniz eskidir: paketi güncelleyin
> ya da kodda `pin_sccb_sda/scl` yerine `pin_sscb_sda/scl` yazın.

### 4) Telefonda açma ve ana ekrana ekleme
1. Telefonu **Siginak360** Wi-Fi ağına bağlayın (şifre: `siginak360`).
   "Bu ağda internet yok" uyarısı çıkarsa **bağlı kal** seçin.
2. Tarayıcıda `http://192.168.4.1` adresini açın.
3. Uygulama gibi kullanmak için:
   - **iPhone:** Safari › Paylaş ⬆️ › **Ana Ekrana Ekle**
   - **Android:** Chrome › ⋮ › **Ana ekrana ekle**

## Uygulama özellikleri
- 6 sensör kutusu, 2 saniyede bir yenilenir
- Gaz, yağmur, yakınlık ve sıcaklık için **alarm bandı** ve isteğe bağlı alarm sesi
- Kamera: **canlı yayın** (MJPEG). Telefon yayını açamazsa otomatik olarak **fotoğraf yenileme modu**na geçer
- Kartların bağlantı durumu ayrı ayrı gösterilir
- Ayarlar: kart adresleri değiştirilebilir (ör. ev Wi-Fi'ında denerken)
- İnternetten (GitHub Pages) açılınca **demo modu** ve kurulum talimatı gösterilir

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
