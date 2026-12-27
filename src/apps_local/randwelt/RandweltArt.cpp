#include "RandweltArt.h"

#include <cstdlib>

#include "../../fontIds.h"

namespace randwelt {
namespace {

// cos/sin in 1/1024 für zwölf Ecken.
constexpr int kCos[12] = {1024, 887, 512, 0, -512, -887, -1024, -887, -512, 0, 512, 887};
constexpr int kSin[12] = {0, 512, 887, 1024, 887, 512, 0, -512, -887, -1024, -887, -512};

int wobble(uint32_t& seed, const int amount) {
  seed = seed * 1103515245u + 12345u;
  return static_cast<int>((seed >> 16) % (2u * amount + 1u)) - amount;
}

// Zeichnet in Figurenkoordinaten: Ursprung in Körpermitte, Maßstab size/4.
struct Figure {
  const Sketch& s;
  int cx;
  int cy;
  int turn;  // 0 steht, +1/-1 liegt
  int size = 6;

  void map(const int x, const int y, int& outX, int& outY) const {
    const int sx = x * size / 4;
    const int sy = y * size / 4;
    outX = cx + (turn == 0 ? sx : -turn * sy);
    outY = cy + (turn == 0 ? sy : turn * sx);
  }
  void line(const int x1, const int y1, const int x2, const int y2, const int width = 4) const {
    int ax, ay, bx, by;
    map(x1, y1, ax, ay);
    map(x2, y2, bx, by);
    s.line(ax, ay, bx, by, width, 2);
  }
  void circle(const int x, const int y, const int r, const int width = 3) const {
    int ax, ay;
    map(x, y, ax, ay);
    s.circle(ax, ay, r * size / 4, width);
  }
  void label(const int x, const int y, const char* value) const {
    if (turn != 0) return;  // Schrift lässt sich nicht kippen
    int ax, ay;
    map(x, y, ax, ay);
    s.label(ax, ay, value);
  }
  void dot(const int x, const int y, const int r = 3) const {
    int ax, ay;
    map(x, y, ax, ay);
    s.dot(ax, ay, r * size / 4);
  }
  void rect(const int x, const int y, const int w, const int h, const int width = 3) const {
    line(x, y, x + w, y, width);
    line(x + w, y, x + w, y + h, width);
    line(x + w, y + h, x, y + h, width);
    line(x, y + h, x, y, width);
  }
};

}  // namespace

void Sketch::line(const int x1, const int y1, const int x2, const int y2, const int width, const int over) const {
  uint32_t seed = static_cast<uint32_t>(x1 * 73856093) ^ static_cast<uint32_t>(y1 * 19349663) ^
                  static_cast<uint32_t>(x2 * 83492791) ^ static_cast<uint32_t>(y2 * 2971215073u);
  const int dx = x2 - x1;
  const int dy = y2 - y1;
  const int longest = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
  const int ox = (longest > 0 && over > 0) ? dx * over / longest : 0;
  const int oy = (longest > 0 && over > 0) ? dy * over / longest : 0;
  const int ax = x1 - ox + wobble(seed, 1);
  const int ay = y1 - oy + wobble(seed, 1);
  const int bx = x2 + ox + wobble(seed, 1);
  const int by = y2 + oy + wobble(seed, 1);
  const int mx = (ax + bx) / 2 + wobble(seed, longest > 40 ? 2 : 1);
  const int my = (ay + by) / 2 + wobble(seed, longest > 40 ? 2 : 1);
  renderer.drawLine(ax, ay, mx, my, width, true);
  renderer.drawLine(mx, my, bx, by, width, true);
}

void Sketch::box(const int x, const int y, const int w, const int h, const int width, const bool fill) const {
  if (fill) renderer.fillRect(x, y, w, h, false);
  line(x, y, x + w, y, width, 6);
  line(x + w, y, x + w, y + h, width, 6);
  line(x + w, y + h, x, y + h, width, 6);
  line(x, y + h, x, y, width, 6);
}

void Sketch::hatch(const int x, const int y, const int w, const int h, const int gap, const int width) const {
  // Schräge Striche x = x + d + (y+h - yy)*7/10, auf das Rechteck beschnitten.
  for (int d = -(h * 7 / 10); d < w; d += gap) {
    int y0 = 0;  // Höhe über der Unterkante
    int y1 = h;
    if (d < 0) y0 = (-d) * 10 / 7;
    if (d + h * 7 / 10 > w) y1 = (w - d) * 10 / 7;
    if (y1 > h) y1 = h;
    if (y0 >= y1) continue;
    renderer.drawLine(x + d + y0 * 7 / 10, y + h - y0, x + d + y1 * 7 / 10, y + h - y1, width, true);
  }
}

void Sketch::card(const int x, const int y, const int w, const int h) const {
  hatch(x + w + 2, y + 9, 9, h, 4);
  hatch(x + 9, y + h + 2, w, 9, 4);
  box(x, y, w, h);
}

void Sketch::inked(const int x, const int y, const int w, const int h) const {
  renderer.fillRect(x + 2, y + 2, w - 4, h - 4, true);
  box(x, y, w, h, 2, false);
}

void Sketch::bar(const int x, const int y, const int w, const int value, const int max) const {
  box(x, y, w, 16);
  if (value <= 0 || max <= 0) return;
  const int filled = static_cast<int>(static_cast<long>(w - 4) * (value > max ? max : value) / max);
  if (filled > 0) hatch(x + 2, y + 2, filled, 12, 3, 2);
}

void Sketch::circle(const int cx, const int cy, const int radius, const int width) const {
  for (int i = 0; i < 12; ++i) {
    const int j = (i + 1) % 12;
    line(cx + radius * kCos[i] / 1024, cy + radius * kSin[i] / 1024, cx + radius * kCos[j] / 1024,
         cy + radius * kSin[j] / 1024, width);
  }
}

void Sketch::dot(const int cx, const int cy, const int radius) const {
  renderer.fillRoundedRect(cx - radius, cy - radius, radius * 2, radius * 2, radius, Color::Black);
}

void Sketch::triangle(const int cx, const int cy, const bool up) const {
  const int xs[3] = {cx - 7, cx + 7, cx};
  const int ys[3] = {up ? cy + 6 : cy - 6, up ? cy + 6 : cy - 6, up ? cy - 6 : cy + 6};
  renderer.fillPolygon(xs, ys, 3, true);
}

void Sketch::burst(const int cx, const int cy, const int radius) const {
  int xs[24];
  int ys[24];
  for (int i = 0; i < 24; ++i) {
    const int r = (i % 2) ? radius * 2 / 3 : radius;
    xs[i] = cx + r * kCos[i / 2] / 1024;
    ys[i] = cy + r * kSin[i / 2] / 1024 * 4 / 5;
    if (i % 2) {
      // Innenecke zwischen zwei Zacken.
      xs[i] = cx + r * (kCos[i / 2] + kCos[(i / 2 + 1) % 12]) / 2048;
      ys[i] = cy + r * (kSin[i / 2] + kSin[(i / 2 + 1) % 12]) / 2048 * 4 / 5;
    }
  }
  renderer.fillPolygon(xs, ys, 24, false);
  for (int i = 0; i < 24; ++i) line(xs[i], ys[i], xs[(i + 1) % 24], ys[(i + 1) % 24], 3);
}

void Sketch::book(const int cx, const int cy) const {
  line(cx, cy - 6, cx, cy + 9);
  line(cx, cy - 6, cx - 11, cy - 9);
  line(cx - 11, cy - 9, cx - 11, cy + 6);
  line(cx - 11, cy + 6, cx, cy + 9);
  line(cx, cy - 6, cx + 11, cy - 9);
  line(cx + 11, cy - 9, cx + 11, cy + 6);
  line(cx + 11, cy + 6, cx, cy + 9);
}

void Sketch::label(const int cx, const int cy, const char* value) const {
  const int width = renderer.getTextWidth(UI_10_FONT_ID, value, EpdFontFamily::BOLD);
  renderer.drawText(UI_10_FONT_ID, cx - width / 2, cy - renderer.getLineHeight(UI_10_FONT_ID) / 2, value, true,
                    EpdFontFamily::BOLD);
}

void Sketch::hero(const int cx, const int footY, const int race, const int cls, const bool fallen,
                  const int size) const {
  const Figure f{*this, cx, fallen ? footY - 40 : footY - 64 * size / 4, fallen ? -1 : 0, size};
  // Kopf je Volk.
  if (race == 0) {  // Falzling: gefaltetes Blatt
    f.line(-24, -58, 16, -62);
    f.line(16, -62, 26, -48);
    f.line(26, -48, 22, -16);
    f.line(22, -16, -22, -18);
    f.line(-22, -18, -24, -58);
    f.line(16, -62, 16, -48, 2);
    f.line(16, -48, 26, -48, 2);
  } else if (race == 1) {  // Tintling: Tropfen
    f.line(0, -70, -20, -42);
    f.line(0, -70, 20, -42);
    f.circle(0, -34, 22);
  } else if (race == 2) {  // Leimling
    f.circle(0, -36, 26);
    f.line(-18, -60, -8, -48);
    f.line(8, -62, 4, -50);
    f.line(-26, -36, -20, -20, 6);
  } else {
    f.circle(0, -40, 21);
  }
  f.dot(-8, -40);
  f.dot(8, -40);
  f.line(-6, -28, 6, -28, 2);
  f.line(0, -14, 0, 32, 5);
  f.line(0, -4, -26, 18);
  f.line(0, -4, 28, 10);
  f.line(0, 32, -18, 62);
  f.line(0, 32, 18, 62);
  if (cls == 0) {  // Bleiletter
    f.line(28, 10, 40, -22, 6);
    f.line(32, -28, 50, -20, 9);
  } else if (cls == 1) {  // Zirkel
    f.line(28, 10, 40, 44);
    f.line(28, 10, 52, 38);
    f.circle(28, 8, 4);
  } else {  // Rotstift und Buch
    f.line(22, 20, 46, -34, 5);
    f.line(46, -34, 50, -44, 2);
    f.line(-26, 18, -44, 12);
    f.line(-44, 12, -44, 32);
    f.line(-44, 32, -24, 36);
    f.line(-24, 36, -26, 18);
  }
  if (!fallen) f.line(-34, 64, 34, 64, 2);
}

void Sketch::monster(const int cx, const int footY, const int index, const bool fallen) const {
  const Figure f{*this, cx, fallen ? footY - 50 : footY - 102, fallen ? 1 : 0};
  switch (index) {
    case 0:  // Staubmilbe
      f.circle(0, 20, 30, 4);
      for (const int d : {-1, 1}) {
        for (const int k : {-18, 0, 18}) f.line(k, 20 + d * 26, k + d * 6, 20 + d * 46, 2);
      }
      f.dot(-18, 12);
      f.dot(-6, 12);
      f.line(-24, 34, -8, 30, 2);
      break;
    case 1:  // Silbenfresser
      f.circle(0, 0, 42, 4);
      f.line(-40, 4, 8, 14, 5);
      f.line(8, 14, -32, 32, 5);
      f.dot(-12, -18, 5);
      f.line(-10, 42, -18, 66);
      f.line(14, 40, 20, 66);
      break;
    case 2:  // Druckfehlerteufel
      f.circle(0, -20, 24);
      f.line(-16, -38, -24, -60);
      f.line(-24, -60, -4, -44);
      f.line(10, -44, 28, -60);
      f.line(28, -60, 20, -36);
      f.dot(-10, -24);
      f.dot(6, -24);
      f.line(-10, -10, 8, -12, 2);
      f.line(0, 4, 0, 40);
      f.line(0, 14, -30, 26);
      f.line(-30, 10, -30, 64, 3);
      f.line(-38, 14, -30, 0, 3);
      f.line(-22, 14, -30, 0, 3);
      f.line(0, 40, -14, 66);
      f.line(0, 40, 14, 66);
      f.line(14, 30, 38, 48, 3);
      break;
    case 3:  // Lesezeichendieb
      f.circle(0, -28, 20);
      f.line(-19, -32, 19, -32, 9);
      f.line(-20, -4, 20, -4);
      f.line(20, -4, 28, 64);
      f.line(28, 64, -28, 64);
      f.line(-28, 64, -20, -4);
      f.line(-20, 14, -42, 30);
      f.rect(-52, 20, 12, 46);
      break;
    case 4:  // Schimmelgraf
      f.circle(0, -12, 24);
      f.rect(-18, -66, 36, 30);
      f.line(-30, -36, 30, -36, 6);
      f.dot(-9, -16);
      f.dot(9, -16);
      f.line(-12, 2, 12, 2, 2);
      f.line(-24, 14, -34, 64);
      f.line(24, 14, 34, 64);
      f.line(-34, 64, 34, 64);
      f.circle(-12, 30, 4, 2);
      f.circle(10, 44, 4, 2);
      f.circle(2, 20, 4, 2);
      f.circle(16, 26, 4, 2);
      break;
    case 5:  // Fußnotenschwarm
      f.circle(0, -36, 14);
      f.circle(-30, -10, 14);
      f.circle(24, -6, 14);
      f.circle(-12, 18, 14);
      f.circle(32, 30, 14);
      f.circle(-34, 42, 14);
      f.circle(8, 48, 14);
      f.dot(0, -36);
      f.dot(-30, -10);
      f.dot(24, -6);
      f.dot(-12, 18);
      break;
    case 6:  // Zensor
      f.rect(-34, -50, 68, 104, 4);
      for (int y = -26; y <= -8; y += 3) f.line(-44, y, 44, y, 5);
      f.line(-20, 16, 20, 16);
      f.line(-34, 54, -40, 66);
      f.line(34, 54, 40, 66);
      f.line(-34, 8, -52, 28);
      break;
    case 7:  // Spoilergeist
      f.line(-34, 50, -34, -20);
      f.line(-34, -20, -14, -54);
      f.line(-14, -54, 14, -54);
      f.line(14, -54, 34, -20);
      f.line(34, -20, 34, 50);
      f.line(34, 50, 18, 36);
      f.line(18, 36, 0, 54);
      f.line(0, 54, -18, 36);
      f.line(-18, 36, -34, 50);
      f.dot(-14, -22, 6);
      f.dot(8, -22, 6);
      f.circle(-4, 2, 9);
      break;
    case 8:  // Der Rotstift
      f.line(-26, 42, 14, -62, 7);
      f.line(14, -62, 40, -52, 7);
      f.line(40, -52, 2, 52, 7);
      f.line(-26, 42, -30, 66, 4);
      f.line(-30, 66, 2, 52, 4);
      f.dot(-2, -24, 4);
      f.dot(16, -18, 4);
      f.line(-2, -2, 14, 4);
      break;
    case 9:  // Bücherwurm, der Alte
      f.circle(34, 40, 20, 4);
      f.circle(16, 24, 22, 4);
      f.circle(-6, -26, 30, 4);
      f.circle(-18, -32, 9);
      f.circle(4, -32, 9);
      f.dot(-18, -32);
      f.dot(4, -32);
      f.line(-9, -33, -5, -33, 2);
      f.line(-22, -14, 0, -10, 2);
      f.line(-14, -55, -22, -70, 2);
      f.line(4, -55, 10, -70, 2);
      break;
    case 10:  // Silberfischchen
      f.circle(0, 20, 20);
      f.circle(-6, -12, 16);
      f.line(-12, -24, -30, -58, 2);
      f.line(-2, -26, 6, -62, 2);
      f.dot(-12, -14);
      f.dot(0, -14);
      f.line(8, 36, 30, 54);
      f.line(30, 54, 16, 66, 2);
      f.line(30, 54, 48, 62, 2);
      for (const int d : {-1, 1}) {
        for (const int b : {-6, 12, 28}) f.line(d * 16, b, d * 38, b + 10, 2);
      }
      break;
    case 11:  // Stapelgolem
      f.rect(-32, -66, 58, 26);
      f.dot(-14, -54, 4);
      f.dot(8, -54, 4);
      f.rect(-44, -36, 88, 24);
      f.rect(-36, -8, 80, 24);
      f.rect(-46, 20, 86, 24);
      f.line(-28, 44, -30, 66, 7);
      f.line(22, 44, 26, 66, 7);
      f.line(-44, -24, -60, 10, 6);
      break;
    case 12:  // Die Kleidermotte
      f.circle(0, -6, 12);
      f.line(0, 6, 0, 44, 6);
      for (const int d : {-1, 1}) {
        f.line(d * 8, -10, d * 52, -48);
        f.line(d * 52, -48, d * 44, 8);
        f.line(d * 44, 8, d * 8, 4);
        f.line(d * 4, -18, d * 16, -44, 2);
        f.circle(d * 30, -18, 7, 2);
      }
      break;
    case 13:  // Zwillingsnachdruck
      for (const int d : {-24, 24}) {
        f.circle(d, -28, 19);
        f.dot(d - 7, -30);
        f.dot(d + 5, -30);
        f.line(d, -9, d, 32);
        f.line(d, 32, d - 10, 66);
        f.line(d, 32, d + 10, 66);
        f.line(d, 6, d - 18, 26, 2);
      }
      f.line(-6, 10, 6, 10, 2);
      break;
    case 14:  // Stockfleck
      f.circle(0, 0, 34);
      f.circle(-28, 22, 20);
      f.circle(26, 26, 22);
      f.circle(14, -26, 20);
      f.circle(-22, -24, 16);
      for (int k = -18; k <= 18; k += 8) f.line(k - 6, 22, k + 6, 0, 2);
      f.dot(-12, -8, 5);
      f.dot(12, -8, 5);
      f.line(-24, 46, -28, 66);
      f.line(22, 48, 28, 66);
      break;
    case 15:  // Die Leseflaute
      f.circle(0, 0, 30);
      f.line(-20, -8, -8, -6);
      f.line(8, -6, 20, -8);
      f.line(-10, 14, 10, 14, 2);
      f.line(-30, -20, 0, -52);
      f.line(0, -52, 36, -34);
      f.circle(40, -30, 6, 2);
      f.label(46, -52, "z");
      f.label(58, -66, "Z");
      f.line(-34, 30, 34, 30);
      f.line(-34, 30, -44, 66);
      f.line(34, 30, 44, 66);
      break;
    case 16:  // Der Raubdruck
      f.rect(-30, -46, 60, 84);
      f.rect(-20, -56, 60, 84, 1);
      f.line(-18, -20, -6, -20);
      f.line(6, -20, 18, -20);
      f.line(-14, 6, 14, 2, 2);
      f.label(0, 24, "RAUB");
      f.line(-20, 38, -26, 66);
      f.line(20, 38, 26, 66);
      f.line(30, 0, 58, 20);
      f.line(58, 20, 62, 4, 7);
      break;
    case 17:  // Der Klappentexter
      f.circle(0, -24, 22);
      f.line(-14, -44, 0, -66);
      f.line(0, -66, 14, -44);
      f.dot(-8, -28);
      f.dot(8, -28);
      f.line(-12, -14, 0, -8, 2);
      f.line(0, -8, 12, -14, 2);
      f.line(0, -2, -26, 56);
      f.line(0, -2, 26, 56);
      f.line(-26, 56, 26, 56);
      f.line(8, 10, 44, -10);
      f.rect(38, -34, 24, 30, 2);
      f.label(50, -19, "!");
      f.line(-20, 56, -22, 66);
      f.line(20, 56, 22, 66);
      break;
    case 18:  // Antiquariatsgespenst
      f.line(-40, 56, -30, -30);
      f.line(-30, -30, 0, -60);
      f.line(0, -60, 30, -30);
      f.line(30, -30, 40, 56);
      for (int a = -40; a < 40; a += 16) {
        f.line(a, 56, a + 8, 44, 2);
        f.line(a + 8, 44, a + 16, 56, 2);
      }
      f.circle(-12, -24, 10, 2);
      f.circle(14, -24, 10, 2);
      f.line(-2, -24, 4, -24, 2);
      f.dot(-12, -24);
      f.dot(14, -24);
      f.line(-16, 4, 16, 4, 2);
      f.rect(-20, 14, 40, 22, 2);
      break;
    case kWarden:  // Hüter: ein zugeschlagenes Buch mit Riegel
      f.rect(-40, -44, 80, 100);
      f.line(-26, -44, -26, 56, 2);
      f.dot(-6, -14, 5);
      f.dot(20, -14, 5);
      f.line(-10, -28, 0, -22);
      f.line(24, -28, 14, -22);
      f.line(-6, 14, 22, 14);
      f.line(-20, 56, -28, 66);
      f.line(20, 56, 28, 66);
      f.line(40, 0, 56, -30, 7);
      break;
    default:  // Die letzte Seite
      f.line(-36, -62, 22, -62);
      f.line(22, -62, 42, -42);
      f.line(42, -42, 42, 56);
      f.line(42, 56, -36, 56);
      f.line(-36, 56, -36, -62);
      f.line(22, -62, 22, -42, 2);
      f.line(22, -42, 42, -42, 2);
      f.dot(-14, -20, 6);
      f.dot(16, -20, 6);
      f.line(-28, -36, -6, -28);
      f.line(30, -36, 8, -28);
      f.label(3, 22, "ENDE");
      f.line(-16, 56, -22, 66);
      f.line(20, 56, 26, 66);
      break;
  }
  if (!fallen) f.line(-44, 68, 44, 68, 2);
}

}  // namespace randwelt
