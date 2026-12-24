#pragma once

// The renderer-side half of the Toybox theme: binding real fonts to FreeInkUI's
// font slots, and the one place that notices an overflowing interaction table.
// The tokens themselves are freestanding, in ToyboxTokens.h.

#include <FreeInkUIGfxRenderer.h>
#include <Logging.h>

#include <cstdio>

#include "../../components/TouchChrome.h"
#include "../../fontIds.h"
#include "LocalI18n.h"
#include "ToyboxFonts.h"
#include "ToyboxScreen.h"
#include "ToyboxTokens.h"

namespace toybox {

// Which typefaces a screen speaks in.
//
// Toybox is the shapes -- the black header band, the pill buttons, the hairline
// rows, the proportions -- and those stay shared so the apps read as one system.
// The faces do not: a game gets its own, so you can tell what you are playing
// from across the room without reading a word.
//
// Three slots exist (GfxRendererTarget::FONT_SLOTS), so a game picks three:
// `small` is the dense cut for tiles, `body` is rows and labels, `title` is the
// header band.
struct Faces {
  int small = kTileFontId;
  int body = kUiFontId;
  int title = kDisplayFontId;
};

// Jersey throughout: the fork's default, used by the Games menu and Chess.
inline Faces toyboxFaces() { return Faces{}; }

// Connections speaks Instrument Serif -- chosen because it is the only elegant
// face also condensed enough to set a long word inside a square tile: Lora,
// Fraunces and Young Serif all need more than the tile's whole width for
// "ACTUALLY" at their smallest usable size, while this fits it at a 20px cap.
//
// The header band stays Jersey in every game. The top bar is the fork's chrome,
// not the game's voice, and a shared one is what makes two apps feel like one
// device.
//
// The board starts with Jersey in the body slot so its buttons and status read
// like every other app's, then the activity rebinds that slot to the smaller
// serif cut before drawing tiles. Rebinding costs one assignment, so the
// adapter's three slots are a working set, not a limit on how many faces a
// screen may use: GfxRenderer itself holds a map with no cap, and this fork
// already registers about fifteen.
inline Faces serifBoardFaces() { return Faces{kSerifTileFontId, kUiFontId, kDisplayFontId}; }
inline Faces serifMenuFaces() { return Faces{kButtonFontId, kUiFontId, kDisplayFontId}; }

// For an app whose own surface is a page of prose. The body slot steps down to
// the reading cut so a screenful is a screenful rather than a paragraph; the
// header band keeps the display cut, because the top bar is the fork's chrome
// and a shared one is what makes two apps feel like one device.
inline Faces readingFaces() { return Faces{kTileFontId, kReadingFontId, kDisplayFontId}; }
// Same, for a screen with buttons on it. A button is the device speaking rather
// than the app, so it keeps Jersey; the small slot carries it, because three
// slots is a working set and a list's dense footnote cut and a footer's button
// cut are never wanted on the same screen. Rebinding is one assignment.
inline Faces readingChromeFaces() { return Faces{kButtonFontId, kReadingFontId, kDisplayFontId}; }

// And for a screen whose header band carries a story's title rather than the
// app's name: the title slot takes the bold reading cut so a whole headline
// fits and still reads as a headline. The app's own name stays in the display
// cut on the screen where it *is* the title, which is the front page.
inline Faces readerFaces() { return Faces{kButtonFontId, kReadingFontId, kReadingBoldFontId}; }

// A screen whose content is ONE WORD, sized to be read across a room. All three
// slots carry a different size of the same face, largest in the title slot,
// because the card picks the biggest cut the word fits in and a freestanding
// builder has no way to ask for a rebind mid-layout: whatever it can measure is
// whatever is bound. The 30px cut doubles as this screen's chrome face, which
// is why there is no UI cut here and no need for one -- the only other text is
// two edge labels and a score.
inline Faces cardFaces() { return Faces{kLargeFontId, kDisplayFontId, kHugeFontId}; }

// A front door with a secondary line under its headline and a record line under
// the rule. Both are sentences rather than labels, and at the 20px UI cut a
// sentence runs off a 480px panel and is truncated with an ellipsis Jersey does
// not carry -- so it draws as nothing and the line simply stops. The small slot
// takes the button cut, which fits about half again as much.
inline Faces proseMenuFaces() { return Faces{kButtonFontId, kUiFontId, kDisplayFontId}; }

// A results screen: a header band, a list of words, and one very large number.
// The title slot stays the display cut so the band is not clipped by a face
// meant for a card; the huge cut goes in the BODY slot, which is the only slot
// the score needs, and the list takes the UI cut in the small slot.
inline Faces bigNumberFaces() { return Faces{kButtonFontId, kHugeFontId, kDisplayFontId}; }

// Zeichnet die Toybox-Bildschirme im Stil des übrigen Geräts: Die schwarze
// Kopfleiste wird hell (alles darin tauscht Schwarz und Weiß, also auch Zähler
// und Symbole), der Titel steht in der Oberflächenschrift, Knöpfe sind rund.
class LocalizedTarget final : public fui::DrawTarget {
 public:
  explicit LocalizedTarget(const GfxRenderer& renderer) : target(renderer) {}

  void setFont(const fui::FontId slot, const int gfxFontId) { target.setFont(slot, gfxFontId); }
  fui::DeviceContext deviceContext() const { return target.deviceContext(); }
  fui::Size measureText(const fui::FontId font, const char* text, const fui::TextStyle style) const override {
    return target.measureText(font, localize(text), style);
  }
  int16_t lineHeight(const fui::FontId font) const override { return target.lineHeight(font); }
  void fill(const fui::Rect rect, const fui::Paint paint, const uint8_t radius = 0,
            const uint8_t corners = fui::CornersAll) override {
    // Die Leiste meldet sich selbst: schwarze Füllung über die volle Breite am
    // oberen Rand. Ab hier ist sie hell.
    if (bandBottom == 0 && isHeaderBand(rect, paint)) {
      bandBottom = static_cast<int16_t>(rect.y + rect.height);
      target.fill(rect, fui::Paint::solid(fui::Color::White));
      drawBack(rect);
      return;
    }
    // Die dicke Linie unter der Leiste entfällt.
    if (bandBottom > 0 && rect.x <= 16 && rect.y >= bandBottom && rect.y <= bandBottom + 8 && rect.height <= kRule &&
        rect.width >= deviceContext().width - 32) {
      return;
    }
    target.fill(rect, inBand(rect) ? flipped(paint) : paint, radius > 0 ? radius : buttonRadius(rect), corners);
  }
  void stroke(const fui::Rect rect, const fui::Paint paint, const uint8_t width, const uint8_t radius = 0,
              const uint8_t corners = fui::CornersAll) override {
    target.stroke(rect, inBand(rect) ? flipped(paint) : paint, width, radius > 0 ? radius : buttonRadius(rect),
                  corners);
  }
  void line(const fui::Point from, const fui::Point to, const uint8_t width, const fui::Paint paint) override {
    target.line(from, to, width, from.y < bandBottom && to.y < bandBottom ? flipped(paint) : paint);
  }
  void triangle(const fui::Point a, const fui::Point b, const fui::Point c, const fui::Paint paint) override {
    target.triangle(a, b, c, a.y < bandBottom ? flipped(paint) : paint);
  }
  void text(fui::Rect rect, const char* text, const fui::TextStyle style) override {
    // Der Textkasten darf unten über die Leiste ragen (Unterlängen).
    if (bandBottom == 0 || rect.y + rect.height / 2 >= bandBottom) {
      target.text(rect, localize(text), style);
      return;
    }
    // Platz für „‹“.
    if (rect.x < kTitleLeft) {
      rect.width = static_cast<int16_t>(rect.width - (kTitleLeft - rect.x));
      rect.x = kTitleLeft;
    }
    fui::TextStyle inked = style;
    if (inked.color == fui::Color::White) {
      inked.color = fui::Color::Black;
    } else if (inked.color == fui::Color::Black) {
      inked.color = fui::Color::White;
    }
    if (style.font != fui::GfxRendererTarget::FONT_TITLE) {
      target.text(rect, localize(text), inked);
      return;
    }
    char title[64];
    titleCase(localize(text), title, sizeof(title));
    target.setFont(fui::GfxRendererTarget::FONT_TITLE, UI_LARGE_FONT_ID);
    if (target.measureText(fui::GfxRendererTarget::FONT_TITLE, title, inked).width > rect.width) {
      target.setFont(fui::GfxRendererTarget::FONT_TITLE, UI_12_FONT_ID);
    }
    target.text(rect, title, inked);
    target.setFont(fui::GfxRendererTarget::FONT_TITLE, titleFont);
  }
  void bitmap(const fui::Rect rect, const fui::BitmapRef bitmap, const fui::BitmapMode mode,
              const fui::Paint foreground = fui::Paint::solid(fui::Color::Black),
              const fui::Rotation rotation = fui::Rotation::None) override {
    target.bitmap(rect, bitmap, mode, inBand(rect) ? flipped(foreground) : foreground, rotation);
  }

  int titleFont = kDisplayFontId;

 private:
  static constexpr int16_t kTitleLeft = 44;

  // „‹“ für zurück; die Eingabe wertet den Tipp darauf als Back.
  void drawBack(const fui::Rect& band) {
    const auto cy = static_cast<int16_t>(band.y + band.height / 2);
    const auto black = fui::Paint::solid(fui::Color::Black);
    target.line(fui::Point{28, static_cast<int16_t>(cy - 11)}, fui::Point{17, cy}, 3, black);
    target.line(fui::Point{17, cy}, fui::Point{28, static_cast<int16_t>(cy + 11)}, 3, black);
    touchchrome::headerBackShown = true;
  }

  bool inBand(const fui::Rect& rect) const { return bandBottom > 0 && rect.y + rect.height <= bandBottom; }

  bool isHeaderBand(const fui::Rect& rect, const fui::Paint& paint) const {
    // Manche Bildschirme setzen die Leiste innerhalb der Gehäuseränder an.
    return rect.x <= 16 && rect.y <= 24 && rect.width >= deviceContext().width - 32 && rect.height >= 40 &&
           rect.y + rect.height <= kHeaderHeight + 24 && paint.kind == fui::PaintKind::Solid &&
           paint.color == fui::Color::Black;
  }

  static fui::Paint flipped(fui::Paint paint) {
    if (paint.color == fui::Color::White) {
      paint.color = fui::Color::Black;
    } else if (paint.color == fui::Color::Black) {
      paint.color = fui::Color::White;
    }
    return paint;
  }

  // Breite, flache Rechtecke sind Knöpfe und Zeilen; Spielfelder sind schmaler.
  static uint8_t buttonRadius(const fui::Rect& rect) {
    return rect.width >= 140 && rect.height >= 36 && rect.height <= 96 ? 14 : 0;
  }

  // „SCHIFFE VERSENKEN“ -> „Schiffe Versenken“.
  static void titleCase(const char* text, char* out, const size_t size) {
    size_t i = 0;
    bool start = true;
    for (; text[i] != '\0' && i + 1 < size; ++i) {
      const unsigned char c = static_cast<unsigned char>(text[i]);
      unsigned char lower = c;
      if (!start && c >= 'A' && c <= 'Z') lower = c + ('a' - 'A');
      // Zweites Byte von À bis Þ in UTF-8 (ohne das Malzeichen ×).
      const bool latin1 = i > 0 && static_cast<unsigned char>(text[i - 1]) == 0xC3;
      if (latin1 && i > 1 && text[i - 2] != ' ' && text[i - 2] != '-' && c >= 0x80 && c <= 0x9E && c != 0x97) {
        lower = c + 0x20;
      }
      out[i] = static_cast<char>(lower);
      // Nach dem ersten Byte eines Umlauts beginnt kein neues Wort.
      start = c == ' ' || c == '&' || c == '-' || (start && c == 0xC3);
    }
    out[i] = '\0';
  }

  int16_t bandBottom = 0;
  fui::GfxRendererTarget target;
};

inline LocalizedTarget makeTarget(const GfxRenderer& renderer, const Faces& faces = Faces{}) {
  LocalizedTarget target(renderer);
  // The small slot carries the dense cut, not a small UI face; see ToyboxTokens.h.
  target.setFont(fui::GfxRendererTarget::FONT_SMALL, faces.small);
  target.setFont(fui::GfxRendererTarget::FONT_BODY, faces.body);
  target.setFont(fui::GfxRendererTarget::FONT_TITLE, faces.title);
  target.titleFont = faces.title;
  return target;
}

// Overflow means a control drew but registered no hit rect, which reads to a
// user as a dead button and to a developer as nothing at all. Cheap to check
// once per paint; the alternative is finding it by tapping.
inline void reportOverflow(const Interactions& interactions, const char* screenName) {
  if (interactions.overflowed()) {
    LOG_ERR("TOYBOX", "%s registered more than %d interactions; some controls are not tappable", screenName,
            static_cast<int>(kMaxInteractions));
  }
}

// The rule under the header band. Kept for callers that still draw straight to
// the renderer; screen builders draw it through the DrawTarget instead.
inline void headerRule(const GfxRenderer& renderer) {
  renderer.fillRect(0, kHeaderHeight + 4, renderer.getScreenWidth(), kRule, true);
}

}  // namespace toybox
