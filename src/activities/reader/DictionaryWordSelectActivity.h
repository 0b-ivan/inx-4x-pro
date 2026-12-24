#pragma once

#include <Epub/Page.h>
#include <I18n.h>

#include <memory>
#include <string>
#include <vector>

#include "DictionaryDefinitionActivity.h"
#include "activities/Activity.h"
#include "apps_local/trivia/AwsGlossary.h"
#include "util/Dictionary.h"

// Word selection over the current reader page: Left/Right step through words
// in reading order, Up/Down jump rows, Confirm looks the word up and opens
// DictionaryDefinitionActivity, Back returns to the reader. On touch devices a
// touch-down moves the highlight and a tap on a word looks it up directly.
// Opened by a long press on the page, it looks that word up straight away and
// returns to the reader when the result is closed.
class DictionaryWordSelectActivity final : public Activity {
 public:
  explicit DictionaryWordSelectActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                        std::unique_ptr<Page> page, int marginLeft, int marginTop, bool german)
      : Activity("DictionaryWordSelect", renderer, mappedInput),
        page(std::move(page)),
        marginLeft(marginLeft),
        marginTop(marginTop),
        german(german) {}

  // Screen point of the long press that opened this activity. `term` replaces the
  // word under it, e.g. „DNS“ for a tap on „DNS-Server“.
  void lookUpAt(int x, int y, std::string term = {}) {
    pressedTerm = std::move(term);
    direct = true;
    pressX = x;
    pressY = y;
  }

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  // Redraws the reader's page (word boxes over it), so it follows the reading
  // surface's night-mode polarity; a normal-polarity flash mid-lookup jars.
  bool appliesNightMode() const override { return true; }

 private:
  // Screen box of one selectable word. `text` points into the owned Page's
  // TextBlock arena (NUL-terminated), valid for this activity's lifetime.
  struct WordBox {
    int16_t x;
    int16_t y;
    int16_t width;
    uint16_t row;
    const char* text;
    EpdFontFamily::Style style;
    bool endsLine;
    // The other half of a word split across two lines, -1 otherwise.
    int16_t partner = -1;
  };

  enum class Popup : uint8_t { None, Busy, NotFound, Error };

  void extractWords();
  int closestInRow(uint16_t row, int centerX) const;
  int wordAt(int x, int y) const;
  void moveVertical(int direction);
  void linkSplitWords();
  // AWS-Glossar: Eintrag zum gewählten Wort, sonst nullptr. Ist einer da, steht er als erster Reiter vorn.
  const trivia::GlossaryEntry* glossaryForSelected() const;
  static void fillGlossary(const trivia::GlossaryEntry& entry, DictionaryDefinitionActivity::Content& out);
  void performLookup();
  bool openDictionary(const std::string& name, Dictionary::IndexResult& indexResult, bool showProgress);
  static bool loadTab(void* self, int index, DictionaryDefinitionActivity::Content& out);
  bool lookUpSelected(std::string& definition, std::string& headword, Dictionary::LookupResult& result);
  DictionaryDefinitionActivity::Sheet sheetFor(const WordBox& word) const;
  void drawPage() const;
  void drawWordInverted(const WordBox& word) const;
  static void drawBackground(void* self);
  bool drawHighlightWithSnapshot();
  void drawHints() const;

  std::unique_ptr<Page> page;
  const int marginLeft;
  const int marginTop;
  const bool german;
  bool direct = false;
  bool directPending = false;
  int pressX = 0;
  int pressY = 0;
  std::string pressedTerm;
  int fontId = 0;
  int lineHeight = 0;

  std::vector<WordBox> words;
  int selected = 0;
  uint16_t rowCount = 0;

  Dictionary dict;
  // Folder `dict` currently holds; empty until the first lookup.
  std::string openName;
  // The selected dictionary first, then the other installed ones.
  std::vector<std::string> dictionaries;

  Popup popup = Popup::None;
  StrId popupMsg = StrId::STR_DICT_NOT_FOUND;
  unsigned long popupTime = 0;

  // Differential highlight repaint: the pixels under the current highlight
  // box, so a cursor move restores them and repaints only the two affected
  // boxes instead of re-running the full two-pass page render (which also
  // reloads every SD-font glyph on the page). snapshotIdx is the word whose
  // under-pixels are saved; -1 means the framebuffer no longer holds a clean
  // page (popup drawn, sub-activity shown) and the next render must be full.
  static constexpr size_t SNAPSHOT_CAPACITY = 4096;
  std::unique_ptr<uint8_t[]> snapshot;
  int16_t snapshotX = 0;
  int16_t snapshotY = 0;
  int16_t snapshotW = 0;
  int16_t snapshotH = 0;
  int snapshotIdx = -1;
};
