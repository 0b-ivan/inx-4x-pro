#pragma once

// Zählt gelesene Seiten für das Rollenspiel. Der Reader meldet jedes
// Vorblättern, das Spiel holt die Summe beim Öffnen ab. Ohne angelegten Helden
// wird nichts geschrieben.

#include <cstdint>

namespace randwelt {

// Mindestzeit auf einer Seite, damit sie als gelesen gilt.
constexpr uint32_t kMinPageMs = 15000;
// So oft landet der Zählerstand spätestens auf der Karte.
constexpr uint32_t kFlushEvery = 5;

// Reine Zählregel, ohne Gerät testbar.
class PageCounter {
 public:
  void open(uint32_t nowMs) {
    since = nowMs;
    pending = 0;
  }
  void turn(bool forward, uint32_t nowMs) {
    if (forward && nowMs - since >= kMinPageMs) ++pending;
    since = nowMs;
  }
  uint32_t take() {
    const uint32_t value = pending;
    pending = 0;
    return value;
  }
  uint32_t count() const { return pending; }

 private:
  uint32_t since = 0;
  uint32_t pending = 0;
};

// Vom Reader aufgerufen.
void readerOpened(uint32_t nowMs);
void readerTurned(bool forward, uint32_t nowMs);
void readerClosed();

// Vom Spiel aufgerufen: liefert die gespeicherten Seiten und leert den Zähler.
uint32_t takeStoredPages();

}  // namespace randwelt
