// Lageberechnung - ohne Hardwarezugriff, damit am PC testbar.
#pragma once
#include <math.h>
#include <stdint.h>

struct Vec3 { float x, y, z; };

// Sensor -> Board. Board-Achsen von vorn gesehen: x rechts, y oben, z aus dem Display heraus.
// Der QMI8658C sitzt auf der Rueckseite, Pin 1 oben links (von hinten gesehen):
// Sensor-X zeigt von vorn gesehen nach links, Sensor-Y nach oben, Sensor-Z nach hinten.
// turn/mirror sind nur fuer abweichende Board-Revisionen da (IO0 lang druecken).
inline Vec3 sensorToBoard(Vec3 s, uint8_t turn, bool mirror) {
  Vec3 b = mirror ? Vec3{s.x, s.y, s.z} : Vec3{-s.x, s.y, -s.z};
  for (uint8_t i = 0; i < (turn & 3); i++) b = Vec3{b.y, -b.x, b.z};
  return b;
}

struct Settings {
  float offX = 0, offY = 0;          // Nullpunkt liegend
  float offE[4] = {0, 0, 0, 0};      // Nullpunkt je Kante
  uint8_t turn = 0;
  bool mirror = false;
  bool wide = false;                 // Messbereich 45 statt 10 Grad
};

struct Level {
  bool valid = false;
  bool edge = false;                 // false: liegend (Dosenlibelle), true: hochkant (Roehrenlibelle)
  uint8_t quad = 0;                  // Drehung der Anzeige in 90-Grad-Schritten (Uhrzeigersinn)
  float x = 0, y = 0;                // Neigung liegend, + = rechts/oben hoeher
  float a = 0;                       // Neigung hochkant, + = rechte Seite hoeher
  bool level = false;

  // u: Beschleunigung in Board-Achsen; im Ruhezustand zeigt sie nach oben.
  void update(Vec3 u, const Settings &s) {
    const float R2D = 57.29577951f;
    float n = sqrtf(u.x * u.x + u.y * u.y + u.z * u.z);
    if (n < 0.3f) { valid = false; return; }
    valid = true;
    u.x /= n; u.y /= n; u.z /= n;
    float az = fabsf(u.z);
    if (edge ? az > 0.77f : az < 0.64f) { edge = !edge; level = false; }  // Hysterese um 45 Grad
    float lim = level ? 0.4f : 0.3f;
    if (!edge) {
      quad = 0;
      x = atan2f(u.x, sqrtf(u.y * u.y + u.z * u.z)) * R2D - s.offX;
      y = atan2f(u.y, sqrtf(u.x * u.x + u.z * u.z)) * R2D - s.offY;
      level = fabsf(x) < lim && fabsf(y) < lim;
    } else {
      float th = atan2f(u.x, u.y) * R2D;
      float d = wrap(th - quad * 90.0f);
      if (fabsf(d) > 50.0f) { quad = (uint8_t)(((int)lroundf(th / 90.0f)) & 3); d = wrap(th - quad * 90.0f); }
      a = d - s.offE[quad];
      level = fabsf(a) < lim;
    }
  }
  void zero(Settings &s) const {
    if (edge) s.offE[quad] += a;
    else { s.offX += x; s.offY += y; }
  }
  static float wrap(float d) { while (d > 180) d -= 360; while (d < -180) d += 360; return d; }
};

// Bildpunkt der (aufrecht gezeichneten) Anzeige -> Bildpunkt des Displays
inline void rotatePoint(uint8_t q, int x, int y, int &px, int &py) {
  switch (q & 3) {
    case 0: px = x; py = y; break;
    case 1: px = 127 - y; py = x; break;
    case 2: px = 127 - x; py = 127 - y; break;
    default: px = y; py = 127 - x; break;
  }
}
