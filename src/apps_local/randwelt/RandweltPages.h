#pragma once

// Verbindung zwischen Reader und Rollenspiel. Der Reader meldet Blättern,
// Seiten, Wörter und Buchende; das Spiel holt alles beim Öffnen ab. Ohne
// angelegten Helden wird nichts geschrieben oder gezeichnet.

#include <cstdint>

class GfxRenderer;
class Page;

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
  // true, wenn die Seite zählt.
  bool turn(bool forward, uint32_t nowMs) {
    const bool counts = forward && nowMs - since >= kMinPageMs;
    if (counts) ++pending;
    since = nowMs;
    return counts;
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
void readerOpened(uint32_t nowMs, const char* path);
void readerTurned(bool forward, uint32_t nowMs);
void readerClosed();
// Nach dem Zeichnen einer EPUB-Seite; zeichnet eine Münze, wenn dort eine liegt.
void readerPage(const GfxRenderer& renderer, const Page& page, int fontId, int marginLeft, int marginTop,
                int marginRight, int marginBottom, uint16_t spine, int chapter);
// true, wenn der Tipp eine Münze eingesammelt hat.
bool readerTapCoin(int x, int y);
// Hinweis für die Fußzeile oder nullptr.
const char* readerNote();
void readerFinished(const char* title);
void wordLookedUp(const char* word);

// Vom Spiel aufgerufen: liefert die gespeicherten Seiten und leert den Zähler.
uint32_t takeStoredPages();

}  // namespace randwelt
