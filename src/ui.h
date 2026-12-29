// Anzeige 128x128, gezeichnet in einen Bildspeicher.
#pragma once
#include <Adafruit_GFX.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include "level_math.h"

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) { return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3); }
constexpr uint16_t C_BG = rgb(12, 16, 20), C_TXT = rgb(240, 244, 246), C_DIM = rgb(130, 142, 150);
constexpr uint16_t C_VIAL = rgb(176, 214, 20), C_VIAL_OK = rgb(40, 214, 90), C_RIM = rgb(70, 84, 92);
constexpr uint16_t C_BUB = rgb(240, 255, 190), C_LINE = rgb(20, 40, 10), C_WARN = rgb(255, 170, 30);

class Ui {
 public:
  GFXcanvas16 c{128, 128};

  void draw(const Level &L, const Settings &s, bool hold, const char *toast) {
    c.fillScreen(C_BG);
    if (L.edge) edge(L, s); else flat(L, s);
    if (hold) tag("HOLD", 2, C_WARN);
    if (!L.edge && !toast) {
      c.setFont(nullptr); c.setTextSize(1); c.setTextColor(C_DIM);
      c.setCursor(108, 3); c.print(s.wide ? "45" : "10"); c.drawCircle(122, 4, 1, C_DIM);
    }
    if (toast) {
      c.fillRoundRect(6, 50, 116, 28, 6, C_TXT);
      center(toast, 60, C_BG);
    }
  }
  void message(const char *a, const char *b, const char *d = nullptr) {
    c.fillScreen(C_BG);
    c.setFont(&FreeSansBold9pt7b); c.setTextColor(C_TXT);
    int16_t x, y; uint16_t w, h; c.getTextBounds(a, 0, 0, &x, &y, &w, &h);
    c.setCursor(64 - w / 2 - x, 52); c.print(a);
    center(b, 72, C_DIM); if (d) center(d, 86, C_DIM);
  }

 private:
  static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
  void blend(int x, int y, uint16_t col, float a) {
    if (a <= 0 || x < 0 || y < 0 || x > 127 || y > 127) return;
    uint16_t &p = c.getBuffer()[y * 128 + x];
    if (a >= 1) { p = col; return; }
    int r = (p >> 11) + a * ((col >> 11) - (p >> 11));
    int g = ((p >> 5) & 63) + a * (((col >> 5) & 63) - ((p >> 5) & 63));
    int b = (p & 31) + a * ((col & 31) - (p & 31));
    p = (r << 11) | (g << 5) | b;
  }
  // Kreisflaeche mit geglaettetem Rand
  void disc(float cx, float cy, float r, uint16_t col) {
    for (int y = cy - r - 1; y <= cy + r + 1; y++)
      for (int x = cx - r - 1; x <= cx + r + 1; x++)
        blend(x, y, col, clamp01(r + 0.5f - hypotf(x - cx, y - cy)));
  }
  void ring(float cx, float cy, float r, float w, uint16_t col) {
    for (int y = cy - r - 2; y <= cy + r + 2; y++)
      for (int x = cx - r - 2; x <= cx + r + 2; x++)
        blend(x, y, col, clamp01(w / 2 + 0.5f - fabsf(hypotf(x - cx, y - cy) - r)));
  }
  // Waagrechte Kapsel (Roehrenlibelle)
  void capsule(float cx, float cy, float half, float r, uint16_t col) {
    for (int y = cy - r - 1; y <= cy + r + 1; y++)
      for (int x = cx - half - 1; x <= cx + half + 1; x++) {
        float dx = fabsf(x - cx) - (half - r); if (dx < 0) dx = 0;
        blend(x, y, col, clamp01(r + 0.5f - hypotf(dx, y - cy)));
      }
  }
  void center(const char *t, int y, uint16_t col) {
    c.setFont(nullptr); c.setTextSize(1); c.setTextColor(col);
    c.setCursor(64 - (int)strlen(t) * 3 + 0, y); c.print(t);
  }
  void tag(const char *t, int x, uint16_t col) {
    int w = strlen(t) * 6 + 5;
    c.fillRoundRect(x, 1, w, 11, 3, col);
    c.setFont(nullptr); c.setTextSize(1); c.setTextColor(C_BG); c.setCursor(x + 3, 3); c.print(t);
  }
  static void fmt(char *o, size_t n, float v, bool sign) {
    if (fabsf(v) < 0.05f) v = 0;
    snprintf(o, n, sign ? "%+.1f" : "%.1f", v);
    if (v == 0) snprintf(o, n, "0.0");
    for (char *p = o; *p; p++) if (*p == '.') *p = ',';
  }

  void flat(const Level &L, const Settings &s) {
    const float cx = 63.5f, cy = 53.5f, R = 46, rb = 10.5f;
    float range = s.wide ? 45 : 10, k = (R - rb - 1) / range;
    float dx = L.x * k, dy = -L.y * k, d = hypotf(dx, dy), m = R - rb - 1;
    if (d > m) { dx *= m / d; dy *= m / d; }
    disc(cx, cy, R + 3, C_RIM);
    disc(cx, cy, R, L.level ? C_VIAL_OK : C_VIAL);
    for (int i = 16; i <= (int)R - 3; i++) {
      blend(cx + i, 53, C_LINE, .35f); blend(cx - i + 1, 53, C_LINE, .35f);
      blend(63, cy + i, C_LINE, .35f); blend(63, cy - i + 1, C_LINE, .35f);
    }
    ring(cx, cy, 30, 1, rgb(110, 140, 20));
    disc(cx + dx, cy + dy, rb, C_BUB);
    disc(cx + dx - 3, cy + dy - 4, 2.5f, 0xFFFF);
    ring(cx, cy, 13.5f, 2, C_LINE);
    value('X', L.x, 2); value('Y', L.y, 66);
  }
  void value(char n, float v, int x) {
    char t[10]; fmt(t, sizeof t, v, true);
    c.setFont(nullptr); c.setTextSize(1); c.setTextColor(C_DIM); c.setCursor(x, 114); c.print(n);
    c.setFont(&FreeSansBold9pt7b); c.setTextColor(fabsf(v) < 0.3f ? C_VIAL_OK : C_TXT);
    c.setCursor(x + 8, 122); c.print(t);
  }

  void edge(const Level &L, const Settings &) {
    const float cy = 38;
    float off = L.a / 10.0f * 38;
    if (off > 38) off = 38; if (off < -38) off = -38;
    capsule(63.5f, cy, 60, 18, C_RIM);
    capsule(63.5f, cy, 57, 15, L.level ? C_VIAL_OK : C_VIAL);
    capsule(63.5f + off, cy, 17, 11, C_BUB);
    capsule(63.5f + off - 4, cy - 5, 8, 2, 0xFFFF);
    c.fillRect(43, 23, 2, 31, C_LINE); c.fillRect(83, 23, 2, 31, C_LINE);
    char t[10]; fmt(t, sizeof t, L.a, false);
    int16_t x, y; uint16_t w, h;
    c.setFont(&FreeSansBold18pt7b); c.setTextColor(L.level ? C_VIAL_OK : C_TXT);
    c.getTextBounds(t, 0, 0, &x, &y, &w, &h);
    int px = 60 - (int)w / 2;
    c.setCursor(px - x, 98); c.print(t);
    ring(px + w + 7, 77, 3, 2, L.level ? C_VIAL_OK : C_TXT);
    center(L.level ? "im Lot" : L.a > 0 ? "rechts zu hoch" : "links zu hoch", 113, C_DIM);
  }
};
