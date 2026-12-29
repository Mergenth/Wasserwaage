# Wasserwaage – LOLIN S3 Mini Pro

Digitale Wasserwaage für das LOLIN S3 Mini Pro (ESP32-S3FH4R2, 0.85" TFT, QMI8658C). Kein WLAN, keine Zugangsdaten.

- **Liegend:** Dosenlibelle mit X/Y-Neigung
- **Hochkant:** Röhrenlibelle mit Winkel, die Anzeige dreht mit
- Unter 0,3° werden Libelle und RGB-LED grün

| Taster | kurz | lang (2 s) |
|---|---|---|
| IO0 | Bereich 10° / 45° | Achsen um 90° drehen |
| IO47 | aktuelle Lage = Null | Nullpunkte löschen |
| IO48 | Messwert halten | – |

Der Display-Controller (ST7789 oder GC9107) wird beim Start erkannt.

Bauen: `pio run`. Flashen: `Wasserwaage.ino.bin` ab Offset `0x0`. Reagiert das Board beim ersten Flashen nicht: IO0 halten, RESET drücken, IO0 loslassen.
