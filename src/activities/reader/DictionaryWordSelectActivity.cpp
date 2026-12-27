#include "DictionaryWordSelectActivity.h"

#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <Memory.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <cctype>
#include <climits>
#include <cstdlib>
#include <cstring>

#include "CrossPointSettings.h"
#include "apps_local/randwelt/RandweltPages.h"
#include "components/UITheme.h"
#include "util/DictForms.h"
#include "util/DictTabs.h"
#include "util/DictionaryRegistry.h"
#include "util/TermAliases.h"
#include "util/TermMarks.h"

namespace {

constexpr unsigned long POPUP_DURATION_MS = 1500;

// A token is selectable when it has an ASCII alphanumeric or a non-ASCII
// codepoint outside U+2000-U+206F (dashes, bullets and other General
// Punctuation that appear as standalone tokens are not words).
bool isSelectableToken(const char* text) {
  for (const uint8_t* p = reinterpret_cast<const uint8_t*>(text); *p != 0; p++) {
    if (*p < 0x80) {
      if (std::isalnum(*p)) return true;
    } else if (*p == 0xE2 && (p[1] == 0x80 || p[1] == 0x81)) {
      if (p[2] == 0) break;  // truncated sequence: skipping would step past the NUL
      p += 2;                // skip the 3-byte General Punctuation codepoint
    } else {
      return true;
    }
  }
  return false;
}

void indexBuildYield(void*) { vTaskDelay(1); }

}  // namespace

void DictionaryWordSelectActivity::onEnter() {
  Activity::onEnter();
  fontId = SETTINGS.getReaderFontId();
  lineHeight = renderer.getLineHeight(fontId);
  // No null check: a failed allocation just disables the differential
  // fast path (drawHighlightWithSnapshot skips the read), keeping the
  // full-repaint path as the fallback.
  snapshot = makeUniqueNoThrow<uint8_t[]>(SNAPSHOT_CAPACITY);
  extractWords();
  if (direct) {
    const int hit = wordAt(pressX, pressY);
    if (hit >= 0) {
      selected = hit;
      directPending = true;
      requestUpdate();
    }
    return;
  }
  // Start on the middle row's word nearest mid-screen instead of top-left:
  // any word on the page is then at most half a page of moves away.
  if (!words.empty()) {
    const int initial = closestInRow(rowCount / 2, renderer.getScreenWidth() / 2);
    if (initial >= 0) selected = initial;
  }
  requestUpdate();
}

void DictionaryWordSelectActivity::extractWords() {
  words.clear();
  words.reserve(128);
  rowCount = 0;

  // Single walk: collect the selectable words while accumulating their text
  // and styles (~2KB transient string, freed on return). Widths are measured
  // afterwards: merging the page's codepoints into the SD font's persistent
  // advance table first keeps getTextAdvanceX on the in-RAM path instead of
  // loading glyphs from SD one overflow slot at a time.
  std::string pageText;
  pageText.reserve(2048);
  uint8_t styleMask = 0;

  for (const auto& element : page->elements) {
    if (element->getTag() != TAG_PageLine) continue;
    const auto* line = static_cast<const PageLine*>(element.get());
    const auto& block = line->getBlock();
    if (!block || !block->valid()) continue;

    bool rowHasWords = false;
    const int ascender = renderer.getFontAscenderSize(fontId);
    const int rubyShift = block->getRubyShift(ascender);
    for (uint16_t i = 0; i < block->wordCount(); i++) {
      const char* text = block->wordText(i);
      if (!isSelectableToken(text)) continue;

      WordBox box;
      box.x = static_cast<int16_t>(line->xPos + block->wordXpos(i) + marginLeft);
      box.y = static_cast<int16_t>(line->yPos + marginTop + rubyShift);
      box.style = block->wordStyle(i);
      box.width = 0;  // measured below, once the advance table is ready
      box.row = rowCount;
      box.text = text;
      box.endsLine = i + 1 == block->wordCount();
      words.push_back(box);
      rowHasWords = true;

      pageText.append(text);
      pageText.push_back(' ');
      styleMask |= static_cast<uint8_t>(1u << (static_cast<uint8_t>(box.style) & 0x03));
    }
    if (rowHasWords) rowCount++;
  }

  if (styleMask == 0) styleMask = 0x01;  // REGULAR
  renderer.ensureSdCardFontReady(fontId, pageText.c_str(), styleMask);
  for (auto& word : words) {
    word.width = static_cast<int16_t>(renderer.getTextAdvanceX(fontId, word.text, word.style));
  }
  linkSplitWords();
}

// A line ending in '-' continues in the first word of the next line.
void DictionaryWordSelectActivity::linkSplitWords() {
  for (size_t i = 0; i + 1 < words.size(); i++) {
    WordBox& first = words[i];
    WordBox& second = words[i + 1];
    const size_t len = strlen(first.text);
    if (!first.endsLine || len < 2 || first.text[len - 1] != '-' || second.row != first.row + 1) continue;
    first.partner = static_cast<int16_t>(i + 1);
    second.partner = static_cast<int16_t>(i);
  }
}

// Tries the joined spelling of a split word first and the tapped half last, so
// "Ein- und Ausgabe" still finds "und".
bool DictionaryWordSelectActivity::lookUpSelected(std::string& definition, std::string& headword,
                                                  Dictionary::LookupResult& result) {
  const WordBox& word = words[selected];
  if (openName == "de-wikipedia") {
    // Die Zuordnung braucht die Schreibweise im Buch, cleanWord schriebe klein.
    const std::string printed = word.text;
    const auto core = TermMarks::core(printed.c_str());
    const char* article =
        TermAliases::wikipediaArticle(pressedTerm.empty() ? printed.substr(core.start, core.length) : pressedTerm);
    if (article) {
      if (dict.lookup(article, definition, headword, &result)) return true;
      if (result != Dictionary::LookupResult::NotFound) return false;
    }
  }
  if (!pressedTerm.empty()) return dict.lookup(pressedTerm.c_str(), definition, headword, &result);
  if (word.partner >= 0) {
    const bool isFirst = word.partner > selected;
    const WordBox& head = isFirst ? word : words[word.partner];
    const WordBox& tail = isFirst ? words[word.partner] : word;
    std::string primary;
    std::string fallback;
    DictForms::joinSplitWord(head.text, tail.text, primary, fallback);
    for (const std::string* joined : {&primary, &fallback}) {
      if (dict.lookup(joined->c_str(), definition, headword, &result)) return true;
      if (result != Dictionary::LookupResult::NotFound) return false;
    }
  }
  return dict.lookup(word.text, definition, headword, &result);
}

// About half the screen, its edge between two text lines so none is cut in
// half. At the bottom, or at the top when the word would be covered there.
DictionaryDefinitionActivity::Sheet DictionaryWordSelectActivity::sheetFor(const WordBox& word) const {
  const int screenHeight = renderer.getScreenHeight();
  const int half = screenHeight / 2;
  int bottomTop = screenHeight;
  int topEnd = 0;
  for (const WordBox& other : words) {
    const int below = other.y + lineHeight;
    if (below >= half) bottomTop = std::min(bottomTop, below);
    if (other.y <= half) topEnd = std::max(topEnd, static_cast<int>(other.y));
  }
  // A page that ends above the middle, or starts below it, has no line to snap to.
  if (bottomTop > half + 2 * lineHeight) bottomTop = half;
  if (topEnd < half - 2 * lineHeight) topEnd = half;
  if (word.y + lineHeight > bottomTop && word.y >= topEnd) return {0, topEnd};
  return {bottomTop, screenHeight - bottomTop};
}

void DictionaryWordSelectActivity::drawWordInverted(const WordBox& word) const {
  renderer.fillRect(word.x - 2, word.y - 2, word.width + 4, lineHeight + 4, true);
  renderer.sketchBox(word.x - 4, word.y - 4, word.width + 8, lineHeight + 8);
  renderer.drawText(fontId, word.x, word.y, word.text, false, word.style);
}

void DictionaryWordSelectActivity::drawPage() const {
  // Same prewarm-scan-then-render pass the reader uses, so SD-card fonts hit
  // the in-RAM glyph cache during the real draw.
  auto* fcm = renderer.getFontCacheManager();
  auto scope = fcm->createPrewarmScope();
  page->render(renderer, fontId, marginLeft, marginTop);
  scope.endScanAndPrewarm();
  page->render(renderer, fontId, marginLeft, marginTop);
}

// The page behind the definition sheet, with the looked-up word marked.
void DictionaryWordSelectActivity::drawBackground(void* self) {
  const auto* activity = static_cast<DictionaryWordSelectActivity*>(self);
  activity->drawPage();
  if (activity->words.empty()) return;
  const WordBox& word = activity->words[activity->selected];
  activity->drawWordInverted(word);
  if (word.partner >= 0) activity->drawWordInverted(activity->words[word.partner]);
}

// Index of the word whose box (with finger-sized slop) contains the touch
// point; -1 when the touch lands on no word. Boxes never overlap after the
// slop grows them, at worst they touch, so first hit wins.
int DictionaryWordSelectActivity::wordAt(const int x, const int y) const {
  constexpr int SLOP = 4;  // matches the highlight box (+2) plus finger error
  for (int i = 0; i < static_cast<int>(words.size()); i++) {
    const WordBox& word = words[i];
    if (x >= word.x - SLOP && x < word.x + word.width + SLOP && y >= word.y - SLOP && y < word.y + lineHeight + SLOP) {
      return i;
    }
  }
  return -1;
}

// Index of the word in `row` whose horizontal center is closest to centerX;
// -1 when the row has no words.
int DictionaryWordSelectActivity::closestInRow(const uint16_t row, const int centerX) const {
  int best = -1;
  int bestDistance = INT_MAX;
  for (int i = 0; i < static_cast<int>(words.size()); i++) {
    if (words[i].row != row) continue;
    const int distance = std::abs(words[i].x + words[i].width / 2 - centerX);
    if (distance < bestDistance) {
      bestDistance = distance;
      best = i;
    }
  }
  return best;
}

void DictionaryWordSelectActivity::moveVertical(const int direction) {
  const WordBox& current = words[selected];
  const int targetRow = static_cast<int>(current.row) + direction;
  if (targetRow < 0 || targetRow >= static_cast<int>(rowCount)) return;

  const int best = closestInRow(static_cast<uint16_t>(targetRow), current.x + current.width / 2);
  if (best >= 0 && best != selected) {
    selected = best;
    requestUpdate();
  }
}

// Opens `name` and builds its index if needed, so a lookup can follow.
bool DictionaryWordSelectActivity::openDictionary(const std::string& name, Dictionary::IndexResult& indexResult,
                                                  const bool showProgress) {
  indexResult = Dictionary::IndexResult::Ok;
  if (openName != name) {
    openName.clear();
    if (!dict.open(name.c_str())) return false;
    openName = name;
    dict.setGerman(german);
  }
  if (!dict.needsIndex()) return true;
  if (showProgress) {
    popup = Popup::Busy;
    popupMsg = StrId::STR_DICT_INDEXING;
    requestUpdateAndWait();
  }
  return dict.buildIndex(&indexBuildYield, nullptr, &indexResult);
}

const trivia::GlossaryEntry* DictionaryWordSelectActivity::glossaryForSelected() const {
  const std::string text = pressedTerm.empty() ? std::string(words[selected].text) : pressedTerm;
  const auto core = TermMarks::core(text.c_str());
  const std::string token = text.substr(core.start, core.length);
  for (const auto& entry : trivia::kAwsGlossary) {
    if (token == entry.match) return &entry;
  }
  return nullptr;
}

void DictionaryWordSelectActivity::fillGlossary(const trivia::GlossaryEntry& entry,
                                                DictionaryDefinitionActivity::Content& out) {
  out.headword = entry.term;
  out.definition = I18N.getLanguage() == Language::DE ? entry.de : entry.en;
  out.html = false;
}

// Called by the sheet when another tab is tapped.
bool DictionaryWordSelectActivity::loadTab(void* self, const int index, DictionaryDefinitionActivity::Content& out) {
  auto* activity = static_cast<DictionaryWordSelectActivity*>(self);
  // Ohne Treffer steht das angetippte Wort als Überschrift da.
  const std::string tapped = activity->pressedTerm.empty()
                                 ? Dictionary::cleanWord(activity->words[activity->selected].text)
                                 : activity->pressedTerm;
  int dictionary = index;
  if (const auto* entry = activity->glossaryForSelected()) {
    if (index == 0) {
      fillGlossary(*entry, out);
      return true;
    }
    dictionary--;
  }
  Dictionary::IndexResult indexResult = Dictionary::IndexResult::Ok;
  if (!activity->openDictionary(activity->dictionaries[dictionary], indexResult, false)) {
    out.headword = tapped;
    out.definition = tr(STR_DICT_ERROR);
    return false;
  }
  Dictionary::LookupResult result = Dictionary::LookupResult::NotFound;
  if (!activity->lookUpSelected(out.definition, out.headword, result)) {
    out.headword = tapped;
    out.definition = result == Dictionary::LookupResult::NotFound    ? tr(STR_DICT_NOT_FOUND)
                     : result == Dictionary::LookupResult::LowMemory ? tr(STR_DICT_LOW_MEMORY)
                                                                     : tr(STR_DICT_READ_FAILED);
    return false;
  }
  out.html = activity->dict.definitionsAreHtml();
  return true;
}

void DictionaryWordSelectActivity::performLookup() {
  if (dictionaries.empty()) {
    std::vector<DictionaryEntry> found;
    DictionaryRegistry::discover(found);
    std::vector<std::string> installed;
    installed.reserve(found.size());
    for (const auto& entry : found) installed.push_back(entry.name);
    dictionaries = DictTabs::order(SETTINGS.dictionaryName, installed);
  }

  popup = Popup::Busy;
  popupMsg = StrId::STR_DICT_LOOKING_UP;
  requestUpdateAndWait();  // paint the page + busy popup before blocking on SD

  // The selected dictionary decides what is reported on a failure; on a plain
  // miss the other dictionaries get their turn.
  bool ok = false;
  bool found = false;
  int active = 0;
  Dictionary::IndexResult indexResult = Dictionary::IndexResult::Ok;
  Dictionary::LookupResult result = Dictionary::LookupResult::NotFound;
  std::string definition;
  std::string headword;
  const auto* glossary = glossaryForSelected();
  for (size_t i = 0; i < dictionaries.size() && !found && !glossary; i++) {
    Dictionary::IndexResult tabIndex = Dictionary::IndexResult::Ok;
    Dictionary::LookupResult tabResult = Dictionary::LookupResult::NotFound;
    const bool opened = openDictionary(dictionaries[i], tabIndex, true);
    found = opened && lookUpSelected(definition, headword, tabResult);
    if (i == 0) {
      ok = opened;
      indexResult = tabIndex;
      result = tabResult;
      if (!found && (!opened || tabResult != Dictionary::LookupResult::NotFound)) break;
    }
    if (found) active = static_cast<int>(i);
  }

  if (found || glossary) {
    randwelt::wordLookedUp(headword.empty() ? words[selected].text : headword.c_str());
    popup = Popup::None;
    DictionaryDefinitionActivity::Tabs tabs;
    tabs.labels.reserve(DictTabs::MAX_TABS);
    DictionaryDefinitionActivity::Content content;
    if (glossary) {
      tabs.labels.push_back("AWS");
      fillGlossary(*glossary, content);
    } else {
      content = {std::move(headword), std::move(definition), dict.definitionsAreHtml()};
    }
    for (const auto& name : dictionaries) {
      if (tabs.labels.size() < DictTabs::MAX_TABS) tabs.labels.push_back(DictTabs::label(name));
    }
    tabs.active = active;
    tabs.load = &DictionaryWordSelectActivity::loadTab;
    tabs.context = this;
    startActivityForResult(std::make_unique<DictionaryDefinitionActivity>(
                               renderer, mappedInput, std::move(content), std::move(tabs),
                               &DictionaryWordSelectActivity::drawBackground, this, sheetFor(words[selected])),
                           [this](const ActivityResult&) {
                             if (direct) {
                               finish();
                               return;
                             }
                             requestUpdate();
                           });
    return;
  }
  // Name the failure: a genuine miss is "Not found"; a word that WAS found but
  // couldn't be read is a real error — and we distinguish decompression from a
  // low-memory allocation from a generic read error.
  if (!ok) {
    popup = Popup::Error;
    // An index build allocates a scan buffer, so it fails the same way lookups
    // do on a fragmented heap — name that rather than a generic error.
    switch (indexResult) {
      case Dictionary::IndexResult::LowMemory:
        popupMsg = StrId::STR_DICT_LOW_MEMORY;
        break;
      case Dictionary::IndexResult::ReadError:
        popupMsg = StrId::STR_DICT_READ_FAILED;
        break;
      case Dictionary::IndexResult::Ok:
      default:
        popupMsg = StrId::STR_DICT_ERROR;  // dict.open() failed, not the index
        break;
    }
  } else {
    switch (result) {
      case Dictionary::LookupResult::Decompress:
        popup = Popup::Error;
        popupMsg = StrId::STR_DICT_DECOMPRESS_ERROR;
        break;
      case Dictionary::LookupResult::LowMemory:
        popup = Popup::Error;
        popupMsg = StrId::STR_DICT_LOW_MEMORY;
        break;
      case Dictionary::LookupResult::ReadError:
        popup = Popup::Error;
        popupMsg = StrId::STR_DICT_READ_FAILED;
        break;
      case Dictionary::LookupResult::NotFound:
      default:
        popup = Popup::NotFound;
        popupMsg = StrId::STR_DICT_NOT_FOUND;
        break;
    }
  }
  popupTime = millis();
  requestUpdate();
}

void DictionaryWordSelectActivity::loop() {
  if (direct) {
    if (directPending) {
      directPending = false;
      performLookup();
      return;
    }
    // A press on no word, or the end of the "not found" popup.
    if (popup == Popup::None || millis() - popupTime >= POPUP_DURATION_MS) finish();
    return;
  }

  if (popup == Popup::NotFound || popup == Popup::Error) {
    if (millis() - popupTime >= POPUP_DURATION_MS) {
      popup = Popup::None;
      requestUpdate();
    }
    return;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    finish();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm) && !words.empty()) {
    performLookup();
    return;
  }

  if (words.empty()) return;

  // Touch: a touch-down moves the highlight to the touched word (differential
  // repaint), a tap on a word selects and looks it up in one go.
  int tx = 0;
  int ty = 0;
  if (mappedInput.wasScreenTouchDown(tx, ty)) {
    const int hit = wordAt(tx, ty);
    if (hit >= 0 && hit != selected) {
      selected = hit;
      requestUpdate();
    }
    return;
  }
  if (mappedInput.wasScreenTapped(tx, ty)) {
    const int hit = wordAt(tx, ty);
    if (hit >= 0) {
      selected = hit;
      performLookup();
    }
    return;
  }

  const bool hasNextWord = selected + 1 < static_cast<int>(words.size());
  if (mappedInput.wasPressed(MappedInputManager::Button::ScreenLeft) && selected > 0) {
    selected--;
    requestUpdate();
  } else if (mappedInput.wasPressed(MappedInputManager::Button::ScreenRight) && hasNextWord) {
    selected++;
    requestUpdate();
  } else if (mappedInput.wasPressed(MappedInputManager::Button::ScreenUp)) {
    moveVertical(-1);
  } else if (mappedInput.wasPressed(MappedInputManager::Button::ScreenDown)) {
    moveVertical(1);
  }
}

// Saves the pixels under words[selected]'s highlight box, then draws the
// highlight over them. Returns false when the pixels could not be saved
// (no buffer / oversize box) — the highlight is drawn regardless, but the
// next cursor move must do a full repaint.
bool DictionaryWordSelectActivity::drawHighlightWithSnapshot() {
  const WordBox& word = words[selected];
  // Im Skizzenstil ragt der Rahmen über die Markierung hinaus und muss mit gesichert werden.
  const int margin = GfxRenderer::isSketchStyle() ? GfxRenderer::SKETCH_BOX_MARGIN : 0;
  int hx = word.x - 2 - margin;
  int hy = word.y - 2 - margin;
  int hw = word.width + 4 + 2 * margin;
  int hh = lineHeight + 4 + 2 * margin;
  // Clamp to the panel so save, draw and restore all use the same box.
  if (hx < 0) {
    hw += hx;
    hx = 0;
  }
  if (hy < 0) {
    hh += hy;
    hy = 0;
  }

  bool saved = false;
  if (snapshot && hw > 0 && hh > 0) {
    saved = renderer.readFramebufferRegion(hx, hy, hw, hh, snapshot.get(), SNAPSHOT_CAPACITY) > 0;
  }
  snapshotX = static_cast<int16_t>(hx);
  snapshotY = static_cast<int16_t>(hy);
  snapshotW = static_cast<int16_t>(hw);
  snapshotH = static_cast<int16_t>(hh);
  snapshotIdx = saved ? selected : -1;

  renderer.fillRect(word.x - 2, word.y - 2, word.width + 4, lineHeight + 4, true);
  renderer.sketchBox(word.x - 4, word.y - 4, word.width + 8, lineHeight + 8);
  renderer.drawText(fontId, word.x, word.y, word.text, false, word.style);
  return saved;
}

// Front-button bar (Back/Confirm/Left/Right). Drawn last on every repaint
// path, including the differential highlight-only path, so it always ends
// up as the top layer even when a highlighted word's box falls under a
// hint's screen area. No side-button hints: the full-bleed reader page has no
// spare gutter for them, so a hint box there would hide text.
void DictionaryWordSelectActivity::drawHints() const {
  if (direct) return;
  // No selectable word on this page: Confirm and navigation are all no-ops
  // (guarded by words.empty() in loop()/performLookup), so only Back does
  // anything and only Back is hinted.
  if (words.empty()) {
    const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
    return;
  }
  const auto labels = mappedInput.mapDirectionalLabels(tr(STR_BACK), tr(STR_LOOKUP), tr(STR_DIR_LEFT),
                                                       tr(STR_DIR_RIGHT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

void DictionaryWordSelectActivity::render(RenderLock&&) {
  // Differential fast path: only the highlight moved and the framebuffer
  // still holds a clean page (no popup or sub-activity since the last full
  // repaint). Restore the pixels under the old highlight, draw the new one,
  // and push — skipping the two-pass page render entirely.
  if (popup == Popup::None && snapshotIdx >= 0 && !words.empty() && selected != snapshotIdx) {
    renderer.writeFramebufferRegion(snapshotX, snapshotY, snapshotW, snapshotH, snapshot.get());
    // The full path's PrewarmScope cleared the glyph cache on exit; batch-load
    // just the highlighted word's glyphs before drawing them white-on-black.
    renderer.getFontCacheManager()->prewarmCache(
        fontId, words[selected].text, static_cast<uint8_t>(1u << (static_cast<uint8_t>(words[selected].style) & 0x03)));
    if (drawHighlightWithSnapshot()) {
      drawHints();
      renderer.displayBuffer(HalDisplay::FAST_REFRESH);
      return;
    }
    // Snapshot failed (oversize box) — fall through to a full repaint.
  }

  renderer.clearScreen();

  drawPage();

  if (!words.empty()) {
    drawHighlightWithSnapshot();
    if (direct && words[selected].partner >= 0) drawWordInverted(words[words[selected].partner]);
  }

  drawHints();

  if (popup != Popup::None) {
    // The popup overdraws the page, so the snapshot no longer matches the
    // framebuffer — force the next render onto the full-repaint path.
    snapshotIdx = -1;
    // drawPopup overlays the framebuffer and refreshes the display itself.
    // I18N.get directly: tr() only accepts literal key names.
    GUI.drawPopup(renderer, I18N.get(popupMsg));
    return;
  }
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
