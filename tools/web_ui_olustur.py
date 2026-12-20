"""
Arayüz dosyalarını (index.html, manifest.json, ikonlar) sıkıştırıp
firmware/SensorKarti_v2/web_ui.h dosyasına gömer.

index.html'i her değiştirdiğinizde proje klasöründe çalıştırın:
    python tools/web_ui_olustur.py
sonra SensorKarti_v2'yi karta yeniden yükleyin.
"""
import gzip
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "firmware" / "SensorKarti_v2" / "web_ui.h"

FILES = [
    ("/index.html", "index.html", "text/html; charset=utf-8"),
    ("/manifest.json", "manifest.json", "application/manifest+json"),
    ("/icon-192.png", "icon-192.png", "image/png"),
    ("/icon-512.png", "icon-512.png", "image/png"),
]


def main():
    lines = [
        "// OTOMATIK OLUSTURULDU — elle düzenlemeyin.",
        "// Kaynak: index.html, manifest.json, ikonlar. Yeniden üretmek için: python tools/web_ui_olustur.py",
        "#pragma once",
        "#include <Arduino.h>",
        "",
        "struct WebAsset { const char* path; const char* type; const uint8_t* data; size_t len; };",
        "",
    ]
    entries = []
    for i, (url, name, mime) in enumerate(FILES):
        raw = (ROOT / name).read_bytes()
        data = gzip.compress(raw, compresslevel=9, mtime=0)
        var = f"asset_{i}"
        lines.append(f"// {name}: {len(raw)} bayt -> gzip {len(data)} bayt")
        lines.append(f"static const uint8_t {var}[] PROGMEM = {{")
        for off in range(0, len(data), 24):
            lines.append("  " + ",".join(f"0x{b:02x}" for b in data[off:off + 24]) + ",")
        lines.append("};")
        lines.append("")
        entries.append(f'  {{"{url}", "{mime}", {var}, sizeof({var})}},')

    lines.append("static const WebAsset WEB_ASSETS[] = {")
    lines.extend(entries)
    lines.append("};")
    lines.append("static const size_t WEB_ASSET_COUNT = sizeof(WEB_ASSETS) / sizeof(WEB_ASSETS[0]);")
    OUT.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"Yazildi: {OUT}")


if __name__ == "__main__":
    main()
