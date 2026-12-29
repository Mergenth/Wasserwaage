// Wasserwaage fuer das LOLIN S3 Mini Pro (ESP32-S3FH4R2, 0.85" 128x128, QMI8658C)
//
// Liegend:  Dosenlibelle mit X/Y-Neigung.  Hochkant: Roehrenlibelle mit Winkel, Anzeige dreht mit.
// IO47 kurz: aktuelle Lage als Null setzen     IO47 lang (2 s): Nullpunkte loeschen
// IO48 kurz: Messwert halten / weiter
// IO0  kurz: Messbereich 10 / 45 Grad          IO0  lang (2 s): Achsen um 90 Grad drehen
//
// Kein WLAN, keine Cloud, keine Zugangsdaten.
#include <Arduino.h>
#include <Preferences.h>
#include <SPI.h>
#include <Wire.h>
#include "ui.h"

namespace pin {
constexpr int SCK_ = 40, MOSI_ = 38, CS = 35, DC = 36, RST = 34, BL = 33;
constexpr int SDA_ = 12, SCL_ = 11, LED = 8, LED_PWR = 7, B_LEFT = 0, B_OK = 47, B_RIGHT = 48;
}

// ---------- Display (ST7789 oder GC9107, wird beim Start erkannt) ----------
class Display {
 public:
  const char *name = "?";
  void begin() {
    for (int p : {pin::CS, pin::DC, pin::RST, pin::SCK_, pin::MOSI_}) pinMode(p, OUTPUT);
    digitalWrite(pin::CS, HIGH);
    reset();
    bool gc = readIsGC9107();
    name = gc ? "GC9107" : "ST7789";
    reset();
    SPI.begin(pin::SCK_, -1, pin::MOSI_, -1);
    SPI.beginTransaction(SPISettings(40000000, MSBFIRST, SPI_MODE0));
    if (gc) initGC9107(); else initGeneric();
    window(0, 0, 129, 128);                       // auch den Speicherrand loeschen
    static uint8_t z[260] = {0};
    for (int i = 0; i < 129; i++) SPI.writeBytes(z, sizeof z);
    digitalWrite(pin::CS, HIGH);
  }
  void push(const uint16_t *src, uint8_t quad) {
    for (int y = 0; y < 128; y++)
      for (int x = 0; x < 128; x++) {
        int px, py; rotatePoint(quad, x, y, px, py);
        out_[py * 128 + px] = __builtin_bswap16(src[y * 128 + x]);
      }
    window(2, 1, 129, 128);
    SPI.writeBytes((const uint8_t *)out_, sizeof out_);
    digitalWrite(pin::CS, HIGH);
  }

 private:
  uint16_t out_[128 * 128];
  void reset() {
    digitalWrite(pin::RST, HIGH); delay(5);
    digitalWrite(pin::RST, LOW); delay(10);
    digitalWrite(pin::RST, HIGH); delay(130);
  }
  // Kennung (Befehl 04h) ueber die gemeinsame Datenleitung lesen. Nur eine eindeutige
  // GC9107-Kennung schaltet um, sonst gilt die allgemeine Initialisierung.
  bool readIsGC9107() {
    digitalWrite(pin::SCK_, LOW); digitalWrite(pin::DC, LOW); digitalWrite(pin::CS, LOW);
    for (int i = 7; i >= 0; i--) {
      digitalWrite(pin::MOSI_, (0x04 >> i) & 1); delayMicroseconds(1);
      digitalWrite(pin::SCK_, HIGH); delayMicroseconds(1);
      digitalWrite(pin::SCK_, LOW);
    }
    pinMode(pin::MOSI_, INPUT); digitalWrite(pin::DC, HIGH);
    uint64_t v = 0;
    for (int i = 0; i < 40; i++) {
      delayMicroseconds(1);
      digitalWrite(pin::SCK_, HIGH); delayMicroseconds(1);
      v = (v << 1) | digitalRead(pin::MOSI_);
      digitalWrite(pin::SCK_, LOW);
    }
    digitalWrite(pin::CS, HIGH); pinMode(pin::MOSI_, OUTPUT);
    Serial.printf("Display-ID: %010llX\n", v);
    for (int s = 0; s <= 16; s++) if (((v >> s) & 0xFFFFFF) == 0x009107) return true;
    return false;
  }
  void cmd(uint8_t c, std::initializer_list<uint8_t> d = {}) {
    digitalWrite(pin::CS, LOW);
    digitalWrite(pin::DC, LOW); SPI.write(c);
    digitalWrite(pin::DC, HIGH); for (uint8_t b : d) SPI.write(b);
  }
  void window(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1) {
    cmd(0x2A, {0, x0, 0, x1}); cmd(0x2B, {0, y0, 0, y1}); cmd(0x2C);
  }
  void initGeneric() {
    cmd(0x11); delay(150);
    cmd(0x3A, {0x55}); cmd(0x36, {0x08}); cmd(0x21); cmd(0x13); delay(10);
    cmd(0x29); delay(50);
  }
  void initGC9107() {
    cmd(0xFE); cmd(0xEF);
    cmd(0xB0, {0xC0}); cmd(0xB2, {0x2F}); cmd(0xB3, {0x03}); cmd(0xB6, {0x19}); cmd(0xB7, {0x01});
    cmd(0xAC, {0xCB}); cmd(0xAB, {0x0E}); cmd(0xB4, {0x04}); cmd(0xA8, {0x19}); cmd(0xB8, {0x08});
    cmd(0xE8, {0x24}); cmd(0xE9, {0x48}); cmd(0xEA, {0x22}); cmd(0xC6, {0x30}); cmd(0xC7, {0x18});
    cmd(0xF0, {0x01, 0x2B, 0x23, 0x3C, 0xB7, 0x12, 0x17, 0x60, 0x00, 0x06, 0x0C, 0x17, 0x12, 0x1F});
    cmd(0xF1, {0x05, 0x2E, 0x2D, 0x44, 0xD6, 0x15, 0x17, 0xA0, 0x02, 0x0D, 0x0D, 0x1A, 0x18, 0x1F});
    cmd(0x3A, {0x55}); cmd(0x36, {0x08}); cmd(0x21);
    cmd(0x11); delay(120); cmd(0x29); delay(20);
  }
};

// ---------- Lagesensor QMI8658C ----------
class Imu {
 public:
  bool begin() {
    for (uint8_t a : {0x6B, 0x6A}) {
      addr_ = a; uint8_t id = 0;
      if (!read(0x00, &id, 1) || id != 0x05) continue;
      write(0x60, 0xB0); delay(50);     // Soft-Reset
      return write(0x02, 0x40)          // CTRL1: Adresse automatisch erhoehen, Little Endian
          && write(0x03, 0x06)          // CTRL2: +-2 g, 125 Hz
          && write(0x06, 0x07)          // CTRL5: Tiefpass fuer die Beschleunigung
          && write(0x08, 0x01);         // CTRL7: nur Beschleunigungssensor
    }
    return false;
  }
  bool accel(Vec3 &v) {
    uint8_t b[6];
    if (!read(0x35, b, 6)) return false;
    auto g = [&](int i) { return (int16_t)(b[i] | (b[i + 1] << 8)) / 16384.0f; };
    v = {g(0), g(2), g(4)};
    return true;
  }

 private:
  uint8_t addr_ = 0x6B;
  bool write(uint8_t r, uint8_t v) {
    Wire.beginTransmission(addr_); Wire.write(r); Wire.write(v); return Wire.endTransmission() == 0;
  }
  bool read(uint8_t r, uint8_t *d, uint8_t n) {
    Wire.beginTransmission(addr_); Wire.write(r);
    if (Wire.endTransmission(false) != 0 || Wire.requestFrom(addr_, n) != n) return false;
    while (n--) *d++ = Wire.read();
    return true;
  }
};

// ---------- Taster ----------
class Button {
 public:
  enum Event { NONE, SHORT, LONG };
  explicit Button(int p) : p_(p) {}
  void begin() { pinMode(p_, INPUT_PULLUP); }
  Event poll() {
    bool d = digitalRead(p_) == LOW; uint32_t t = millis();
    if (d != raw_) { raw_ = d; t_ = t; }
    if (t - t_ < 25) return NONE;
    if (d && !down_) { down_ = true; fired_ = false; start_ = t; }
    if (d && !fired_ && t - start_ > 2000) { fired_ = true; return LONG; }
    if (!d && down_) { down_ = false; return fired_ ? NONE : SHORT; }
    return NONE;
  }

 private:
  int p_; bool raw_ = false, down_ = false, fired_ = false; uint32_t t_ = 0, start_ = 0;
};

Display tft;
Ui ui;
Imu imu;
Level lvl;
Settings cfg;
Preferences prefs;
Button bLeft(pin::B_LEFT), bOk(pin::B_OK), bRight(pin::B_RIGHT);
Vec3 filt{0, 0, 0};
bool imuOk = false, hold = false, primed = false;
char toast[20]; uint32_t toastUntil = 0;

void say(const char *t) { strlcpy(toast, t, sizeof toast); toastUntil = millis() + 1200; }

void load() {
  prefs.begin("waage", false);
  cfg.offX = prefs.getFloat("ox", 0); cfg.offY = prefs.getFloat("oy", 0);
  for (int i = 0; i < 4; i++) { char k[4]; snprintf(k, 4, "e%d", i); cfg.offE[i] = prefs.getFloat(k, 0); }
  cfg.turn = prefs.getUChar("turn", 0) & 3; cfg.mirror = prefs.getBool("mir", false); cfg.wide = prefs.getBool("wide", false);
}
void save() {
  prefs.putFloat("ox", cfg.offX); prefs.putFloat("oy", cfg.offY);
  for (int i = 0; i < 4; i++) { char k[4]; snprintf(k, 4, "e%d", i); prefs.putFloat(k, cfg.offE[i]); }
  prefs.putUChar("turn", cfg.turn); prefs.putBool("mir", cfg.mirror); prefs.putBool("wide", cfg.wide);
}
void clearZero() { cfg.offX = cfg.offY = 0; for (float &e : cfg.offE) e = 0; }

void setup() {
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);  // ohne angeschlossenen PC nicht warten
  pinMode(pin::BL, OUTPUT); digitalWrite(pin::BL, LOW);
  pinMode(pin::LED_PWR, OUTPUT); digitalWrite(pin::LED_PWR, HIGH);
  bLeft.begin(); bOk.begin(); bRight.begin();
  load();
  tft.begin();
  ui.message("Wasserwaage", "LOLIN S3 Mini Pro", "Carenuity");
  tft.push(ui.c.getBuffer(), 0);
  digitalWrite(pin::BL, HIGH);
  Wire.begin(pin::SDA_, pin::SCL_, 400000);
  imuOk = imu.begin();
  Serial.printf("Wasserwaage | Display %s | IMU %s\n", tft.name, imuOk ? "ok" : "FEHLT");
  delay(900);
}

void loop() {
  static uint32_t tS = 0, tD = 0, tL = 0, tR = 0;
  uint32_t t = millis();

  if (!imuOk) {
    if (t - tR > 1000) {
      tR = t; ui.message("Kein Sensor", "QMI8658C antwortet", "nicht (I2C 0x6B)"); tft.push(ui.c.getBuffer(), 0);
      imuOk = imu.begin(); primed = false;
    }
    delay(10); return;
  }

  if (t - tS >= 10) {
    tS = t; Vec3 s; static int fails = 0;
    if (imu.accel(s)) {
      fails = 0;
      if (!primed) { filt = s; primed = true; }
      // Ruhig bei kleinen, schnell bei grossen Aenderungen
      float d = fabsf(s.x - filt.x) + fabsf(s.y - filt.y) + fabsf(s.z - filt.z);
      float k = d > 0.15f ? 0.35f : d > 0.04f ? 0.15f : 0.05f;
      filt.x += k * (s.x - filt.x); filt.y += k * (s.y - filt.y); filt.z += k * (s.z - filt.z);
      if (!hold) lvl.update(sensorToBoard(filt, cfg.turn, cfg.mirror), cfg);
    } else if (++fails > 50) { fails = 0; imuOk = false; return; }
  }

  switch (bOk.poll()) {
    case Button::SHORT: if (!hold && lvl.valid) { lvl.zero(cfg); save(); say("Null gesetzt"); } break;
    case Button::LONG: clearZero(); save(); say("Null geloescht"); break;
    default: break;
  }
  if (bRight.poll() == Button::SHORT) hold = !hold;
  switch (bLeft.poll()) {
    case Button::SHORT: cfg.wide = !cfg.wide; save(); say(cfg.wide ? "Bereich 45 Grad" : "Bereich 10 Grad"); break;
    case Button::LONG: {
      cfg.turn = (cfg.turn + 1) & 3; if (cfg.turn == 0) cfg.mirror = !cfg.mirror;
      clearZero(); save(); char b[20];
      snprintf(b, sizeof b, "Achsen %d%s", cfg.turn * 90, cfg.mirror ? " gesp." : ""); say(b); break;
    }
    default: break;
  }

  if (t - tD >= 33) {
    tD = t;
    ui.draw(lvl, cfg, hold, (int32_t)(toastUntil - t) > 0 ? toast : nullptr);
    tft.push(ui.c.getBuffer(), lvl.quad);
    static int on = -1; int want = lvl.valid && lvl.level;
    if (want != on) { on = want; rgbLedWriteOrdered(pin::LED, LED_COLOR_ORDER_RGB, 0, want ? 12 : 0, 0); }
  }
  if (t - tL >= 250) {
    tL = t;
    if (lvl.edge) Serial.printf("hochkant %d | %.2f\n", lvl.quad * 90, lvl.a);
    else Serial.printf("liegend | X %.2f | Y %.2f\n", lvl.x, lvl.y);
  }
}
