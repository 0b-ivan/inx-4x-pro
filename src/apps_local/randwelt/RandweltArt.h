#pragma once

// Strichzeichnungen der Randwelt. Jede Linie verwackelt nach ihren eigenen
// Koordinaten, damit sie von Bild zu Bild gleich aussieht.

#include <GfxRenderer.h>

namespace randwelt {

class Sketch {
 public:
  // Bild des Kapitelhüters in monster().
  static constexpr int kWarden = 100;

  explicit Sketch(const GfxRenderer& renderer) : renderer(renderer) {}

  void line(int x1, int y1, int x2, int y2, int width = 2, int over = 0) const;
  void box(int x, int y, int w, int h, int width = 2, bool fill = true) const;
  void card(int x, int y, int w, int h) const;
  void inked(int x, int y, int w, int h) const;
  void hatch(int x, int y, int w, int h, int gap = 6, int width = 1) const;
  void bar(int x, int y, int w, int value, int max) const;
  void circle(int cx, int cy, int radius, int width = 2) const;
  void dot(int cx, int cy, int radius) const;
  void triangle(int cx, int cy, bool up) const;
  void burst(int cx, int cy, int radius) const;
  void label(int cx, int cy, const char* value) const;
  void book(int cx, int cy) const;

  // Figuren stehen mit den Füßen bei footY und sind etwa 200 px hoch.
  // fallen legt sie auf die Seite, dir = -1 kippt nach links.
  // size ist der Maßstab in Vierteln.
  void hero(int cx, int footY, int race, int cls, bool fallen = false, int size = 6) const;
  void monster(int cx, int footY, int index, bool fallen = false) const;

 private:
  const GfxRenderer& renderer;
};

}  // namespace randwelt
