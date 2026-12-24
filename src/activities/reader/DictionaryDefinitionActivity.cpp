#include "DictionaryDefinitionActivity.h"

#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>

#include "CrossPointSettings.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/DictHtmlPages.h"
#include "util/HtmlToPlainText.h"

namespace {

// Longest measurable/drawable span. Wrapped lines stay under the screen width
// (far below this); only pathological unbreakable tokens are split at this cap.
constexpr size_t MAX_LINE_BYTES = 191;

// Body text left/right inset, matching the reader's default feel.
#ifndef DICT_VARIANT
#define DICT_VARIANT 0
#endif
constexpr int SIDE_PADDING = DICT_VARIANT ? 24 : 20;
constexpr int SHEET_PADDING = 8;
constexpr int SHEET_RULE = 3;
#if DICT_VARIANT == 1
constexpr int HEADER_HEIGHT = 72;
constexpr int TAB_HEIGHT = 54;
constexpr int FOOTER_HEIGHT = 22;
#elif DICT_VARIANT == 2
constexpr int HEADER_HEIGHT = 50;
constexpr int TAB_HEIGHT = 50;
constexpr int FOOTER_HEIGHT = 0;
#elif DICT_VARIANT == 3
constexpr int HEADER_HEIGHT = 56;
constexpr int TAB_HEIGHT = 0;
constexpr int FOOTER_HEIGHT = 56;
#else
constexpr int HEADER_HEIGHT = 48;
constexpr int TAB_HEIGHT = 44;
constexpr int FOOTER_HEIGHT = 0;
#endif
constexpr int BODY_FONT_ID = NOTOSERIF_12_FONT_ID;

// Styled-path ceiling: the laid-out Pages keep the whole definition resident
// (TextBlock arenas ≈ text + ~7 bytes/word plus per-line objects), roughly
// doubling the string's footprint while this activity is stacked over the
// reader and word-select. Bigger definitions take the span-based plain-text
// path, which holds no per-page copies.
constexpr size_t MAX_STYLED_HTML_BYTES = 16 * 1024;

}  // namespace

void DictionaryDefinitionActivity::onEnter() {
  Activity::onEnter();
  layout();
  requestUpdate();
}

int DictionaryDefinitionActivity::headerHeight() const { return HEADER_HEIGHT + (hasTabs() ? TAB_HEIGHT : 0); }

void DictionaryDefinitionActivity::layout() {
  pages.clear();
  lines.clear();
  currentPage = 0;
  totalPages = 1;
  // Normalize StarDict multi-type separators so the wrap loop and the
  // C-string font APIs below both see the whole definition.
  std::replace(definition.begin(), definition.end(), '\0', '\n');
  if (!(htmlDefinition && definition.size() <= MAX_STYLED_HTML_BYTES && layoutHtmlPages())) {
    definition = htmlToPlainText(definition);
    wrapText();
  }
}

void DictionaryDefinitionActivity::showTab(const int index) {
  if (index == tabs.active || !tabs.load) return;
  {
    // Das erste Nachschlagen in einem Wörterbuch baut erst den Index.
    RenderLock lock(*this);
    GUI.drawPopup(renderer, tr(STR_DICT_LOOKING_UP));
  }
  Content content;
  const bool found = tabs.load(tabs.context, index, content);
  {
    RenderLock lock(*this);
    tabs.active = index;
    headword = std::move(content.headword);
    definition = std::move(content.definition);
    htmlDefinition = found && content.html;
    layout();
  }
  requestUpdate();
}

void DictionaryDefinitionActivity::drawTabs(const int top) const {
  const int width = renderer.getScreenWidth() - 2 * SIDE_PADDING;
  const int count = static_cast<int>(tabs.labels.size());
  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
#if DICT_VARIANT == 1
  // Segmentschalter.
  renderer.drawRoundedRect(SIDE_PADDING, top, width, 42, 2, 12, true);
  for (int i = 0; i < count; i++) {
    const int x = SIDE_PADDING + i * width / count;
    const int w = SIDE_PADDING + (i + 1) * width / count - x;
    const bool active = i == tabs.active;
    if (active) renderer.fillRoundedRect(x + 4, top + 4, w - 8, 34, 9, Color::Black);
    const char* label = tabs.labels[i].c_str();
    const int textWidth = renderer.getTextWidth(UI_10_FONT_ID, label);
    renderer.drawText(UI_10_FONT_ID, x + (w - textWidth) / 2, top + (42 - lineHeight) / 2, label, !active);
  }
  return;
#elif DICT_VARIANT == 2
  // Unterstrichene Reiter, linksbündig.
  int left = SIDE_PADDING;
  for (int i = 0; i < count; i++) {
    const char* label = tabs.labels[i].c_str();
    const auto style = i == tabs.active ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const int textWidth = renderer.getTextWidth(UI_10_FONT_ID, label, style);
    renderer.drawText(UI_10_FONT_ID, left, top + 6, label, true, style);
    if (i == tabs.active) renderer.fillRect(left, top + TAB_HEIGHT - 16, textWidth, 4, true);
    left += textWidth + 36;
  }
  renderer.fillRect(SIDE_PADDING, top + TAB_HEIGHT - 12, width, 1, true);
  return;
#elif DICT_VARIANT == 3
  // Leiste unten in Daumennähe.
  renderer.fillRect(0, top, renderer.getScreenWidth(), 1, true);
  for (int i = 0; i < count; i++) {
    const int x = i * renderer.getScreenWidth() / count;
    const int w = (i + 1) * renderer.getScreenWidth() / count - x;
    const bool active = i == tabs.active;
    const auto style = active ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const char* label = tabs.labels[i].c_str();
    const int textWidth = renderer.getTextWidth(UI_10_FONT_ID, label, style);
    renderer.drawText(UI_10_FONT_ID, x + (w - textWidth) / 2, top + 20, label, true, style);
    if (active) renderer.fillRoundedRect(x + (w - textWidth) / 2, top + 1, textWidth, 6, 3, Color::Black);
  }
  return;
#endif
  for (int i = 0; i < count; i++) {
    const int x = SIDE_PADDING + i * width / count;
    const int w = SIDE_PADDING + (i + 1) * width / count - x;
    const bool active = i == tabs.active;
    if (active) renderer.fillRect(x, top, w, TAB_HEIGHT - 8, true);
    const char* label = tabs.labels[i].c_str();
    const int textWidth = renderer.getTextWidth(UI_10_FONT_ID, label);
    renderer.drawText(UI_10_FONT_ID, x + (w - textWidth) / 2, top + (TAB_HEIGHT - 8 - lineHeight) / 2, label, !active);
  }
  renderer.fillRect(SIDE_PADDING, top + TAB_HEIGHT - 8, width, 1, true);
}

DictionaryDefinitionActivity::BodyArea DictionaryDefinitionActivity::bodyArea() const {
  return {renderer.getScreenWidth() - 2 * SIDE_PADDING,
          sheet.height - headerHeight() - 2 * SHEET_PADDING - FOOTER_HEIGHT};
}

// Styled path: lay the HTML definition out through the EPUB chapter parser
// into reader-identical Pages. Frees `definition` on success (the page arenas
// own the text); any failure leaves state untouched for the plain-text path.
bool DictionaryDefinitionActivity::layoutHtmlPages() {
  const BodyArea body = bodyArea();
  if (body.width <= 0 || body.height <= 0) return false;
  if (!buildDictionaryHtmlPages(renderer, definition, static_cast<uint16_t>(body.width),
                                static_cast<uint16_t>(body.height), pages)) {
    return false;
  }
  definition.clear();
  definition.shrink_to_fit();
  totalPages = static_cast<int>(pages.size());
  currentPage = 0;
  return true;
}

int DictionaryDefinitionActivity::measureSpan(const int fontId, const char* text, size_t len) const {
  char buf[MAX_LINE_BYTES + 1];
  len = std::min(len, MAX_LINE_BYTES);
  memcpy(buf, text, len);
  buf[len] = '\0';
  return renderer.getTextAdvanceX(fontId, buf, EpdFontFamily::REGULAR);
}

// Greedy word-wrap of `definition` into byte spans. '\n' breaks lines (blank
// lines survive as paragraph spacing; NULs from multi-type StarDict entries
// were normalized to newlines in onEnter); '\r' is dropped by treating it as
// a space at a token edge.
void DictionaryDefinitionActivity::wrapText() {
  lines.clear();
  lines.reserve(definition.size() / 32 + 8);

  const int fontId = DICT_VARIANT ? BODY_FONT_ID : SETTINGS.getReaderFontId();
  // SD-card fonts: merge every definition codepoint into the persistent
  // advance table up front. Otherwise each unseen codepoint measured below
  // falls back to an on-demand glyph load from SD (8-slot overflow ring).
  renderer.ensureSdCardFontReady(fontId, definition.c_str(), 0x01 /* REGULAR */);

  const BodyArea body = bodyArea();
  const int maxWidth = body.width;
  const int spaceWidth = renderer.getSpaceWidth(fontId, EpdFontFamily::REGULAR);
  const int lineHeight = renderer.getLineHeight(fontId);
  linesPerPage = std::max(1, body.height / lineHeight);

  const char* text = definition.c_str();
  const uint32_t n = static_cast<uint32_t>(definition.size());
  uint32_t lineStart = 0;
  uint32_t lineEnd = 0;  // one past the last token byte on the current line
  int lineWidth = 0;

  const auto flushLine = [&](uint32_t nextStart) {
    lines.push_back({lineStart, static_cast<uint16_t>(lineEnd - lineStart)});
    lineStart = nextStart;
    lineEnd = nextStart;
    lineWidth = 0;
  };

  uint32_t i = 0;
  while (i < n) {
    const char c = text[i];
    if (c == '\n' || c == '\0') {
      flushLine(i + 1);
      i++;
      continue;
    }
    if (c == ' ' || c == '\t' || c == '\r') {
      i++;
      continue;
    }

    // Token: run of non-whitespace bytes, capped at the measure buffer.
    const uint32_t tokenStart = i;
    while (i < n && text[i] != ' ' && text[i] != '\t' && text[i] != '\r' && text[i] != '\n' && text[i] != '\0' &&
           i - tokenStart < MAX_LINE_BYTES) {
      i++;
    }
    // If the byte cap cut the token mid-UTF-8-sequence, back off to the last
    // complete codepoint so measure/draw never see a partial sequence. A
    // natural stop lands on whitespace or the terminating NUL, never on a
    // continuation byte, so this is a no-op there.
    while (i - tokenStart > 1 && (text[i] & 0xC0) == 0x80) i--;
    const uint32_t tokenLen = i - tokenStart;
    const int tokenWidth = measureSpan(fontId, text + tokenStart, tokenLen);

    if (lineEnd == lineStart) {
      lineStart = tokenStart;
      lineEnd = tokenStart + tokenLen;
      lineWidth = tokenWidth;
    } else if (lineWidth + spaceWidth + tokenWidth <= maxWidth &&
               tokenStart + tokenLen - lineStart <= UINT16_MAX) {  // span len must fit Line::len
      lineEnd = tokenStart + tokenLen;
      lineWidth += spaceWidth + tokenWidth;
    } else {
      flushLine(tokenStart);
      lineEnd = tokenStart + tokenLen;
      lineWidth = tokenWidth;
    }

    // An unbreakable token wider than the screen is now alone on the line
    // (any previous content was flushed above): split it at the widest
    // fitting UTF-8 boundary and carry the remainder forward.
    while (lineWidth > maxWidth && lineEnd - lineStart > 1) {
      const uint32_t len = lineEnd - lineStart;
      uint32_t lastFit = 0;
      for (uint32_t f = 1; f <= len; f++) {
        if (f == len || (text[lineStart + f] & 0xC0) != 0x80) {  // codepoint boundary
          if (measureSpan(fontId, text + lineStart, f) > maxWidth) break;
          lastFit = f;
        }
      }
      if (lastFit == 0) {
        // Even a single over-wide glyph must make progress; consume its whole
        // UTF-8 sequence rather than splitting it into invalid fragments.
        lastFit = 1;
        while (lastFit < len && (text[lineStart + lastFit] & 0xC0) == 0x80) lastFit++;
      }
      const uint32_t rest = lineStart + lastFit;
      lineEnd = rest;
      flushLine(rest);
      lineEnd = rest + (len - lastFit);
      lineWidth = measureSpan(fontId, text + lineStart, lineEnd - lineStart);
    }
  }
  if (lineEnd > lineStart) flushLine(n);

  // Trim trailing blank lines so the last page is not empty padding.
  while (!lines.empty() && lines.back().len == 0) lines.pop_back();

  totalPages = std::max(1, (static_cast<int>(lines.size()) + linesPerPage - 1) / linesPerPage);
  currentPage = 0;
}

void DictionaryDefinitionActivity::turnPage(const int delta) {
  const int target = currentPage + delta;
  if (target < 0 || target >= totalPages) return;
  currentPage = target;
  requestUpdate();
}

void DictionaryDefinitionActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    finish();
    return;
  }

  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Left || swipe == MappedInputManager::SwipeDir::Up) {
    turnPage(1);
    return;
  }
  if (swipe == MappedInputManager::SwipeDir::Right || swipe == MappedInputManager::SwipeDir::Down) {
    turnPage(-1);
    return;
  }

  // A tap on the page closes the sheet; inside it the left third pages back.
  int tx = 0;
  int ty = 0;
  if (mappedInput.wasScreenTapped(tx, ty)) {
    if (ty < sheet.top || ty >= sheet.top + sheet.height) {
      finish();
      return;
    }
    const int tabTop =
        DICT_VARIANT == 3 ? sheet.top + sheet.height - FOOTER_HEIGHT : sheet.top + SHEET_PADDING + HEADER_HEIGHT;
    const int tabHeight = DICT_VARIANT == 3 ? FOOTER_HEIGHT : TAB_HEIGHT;
    if (DICT_VARIANT == 1 && ty < tabTop - 8 && tx >= renderer.getScreenWidth() - 80) {
      finish();
      return;
    }
    if (hasTabs() && ty >= tabTop - 8 && ty < tabTop + tabHeight) {
      const int count = static_cast<int>(tabs.labels.size());
      const int width = renderer.getScreenWidth() - 2 * SIDE_PADDING;
      showTab(std::clamp((tx - SIDE_PADDING) * count / width, 0, count - 1));
      return;
    }
    turnPage(tx < renderer.getScreenWidth() / 3 ? -1 : 1);
    return;
  }

  buttonNavigator.onNext([this] { turnPage(1); });
  buttonNavigator.onPrevious([this] { turnPage(-1); });
}

// Draws the current page: a styled Page when the HTML layout succeeded,
// otherwise the wrapped line spans (copied into a stack buffer for NUL
// termination). Called twice per render: once in font-cache scan mode, once
// for the real paint.
void DictionaryDefinitionActivity::drawBody(const int fontId, const int x, const int startY) const {
  if (!pages.empty()) {
    pages[currentPage]->render(renderer, fontId, x, startY);
    return;
  }
  const int lineHeight = renderer.getLineHeight(fontId);
  char buf[MAX_LINE_BYTES + 1];
  const int firstLine = currentPage * linesPerPage;
  const int lastLine = std::min(firstLine + linesPerPage, static_cast<int>(lines.size()));
  for (int i = firstLine; i < lastLine; i++) {
    if (lines[i].len == 0) continue;
    const size_t len = std::min(static_cast<size_t>(lines[i].len), MAX_LINE_BYTES);
    memcpy(buf, definition.c_str() + lines[i].start, len);
    buf[len] = '\0';
    renderer.drawText(fontId, x, startY + (i - firstLine) * lineHeight, buf);
  }
}

void DictionaryDefinitionActivity::render(RenderLock&&) {
  renderer.clearScreen();
  background(backgroundContext);

  const int width = renderer.getScreenWidth();
  renderer.fillRect(0, sheet.top, width, sheet.height, false);
  char counter[16] = "";
  if (totalPages > 1) snprintf(counter, sizeof(counter), "%d/%d", currentPage + 1, totalPages);
  const int counterWidth = renderer.getTextWidth(UI_10_FONT_ID, counter);
#if DICT_VARIANT == 1
  // Blatt mit runden Ecken, Griff und Schließen-Kreuz.
  renderer.drawRoundedRect(0, sheet.top, width, sheet.height + 24, 3, 18, true, true, false, false, true);
  renderer.fillRoundedRect(width / 2 - 30, sheet.top + 10, 60, 5, 2, Color::Black);
  renderer.drawText(NOTOSERIF_18_FONT_ID, SIDE_PADDING, sheet.top + 22, headword.c_str(), true, EpdFontFamily::BOLD);
  const int cx = width - SIDE_PADDING - 18;
  const int cy = sheet.top + 34;
  renderer.drawLine(cx, cy, cx + 18, cy + 18, 3, true);
  renderer.drawLine(cx + 18, cy, cx, cy + 18, 3, true);
  if (hasTabs()) drawTabs(sheet.top + SHEET_PADDING + HEADER_HEIGHT);
  // Seitenpunkte statt „1/5“.
  if (totalPages > 1) {
    const int dots = std::min(totalPages, 9);
    int x = width / 2 - dots * 9;
    for (int i = 0; i < dots; i++, x += 18) {
      const int y = sheet.top + sheet.height - 18;
      if (i == std::min(currentPage, dots - 1))
        renderer.fillRoundedRect(x, y, 10, 10, 5, Color::Black);
      else
        renderer.drawRoundedRect(x, y, 10, 10, 2, 5, true);
    }
  }
#else
  // The rule on the edge that faces the page.
  renderer.fillRect(0, sheet.top == 0 ? sheet.height - SHEET_RULE : sheet.top, width, SHEET_RULE, true);
  const int headerY = sheet.top + SHEET_PADDING + 8;
#if DICT_VARIANT == 2 || DICT_VARIANT == 3
  renderer.drawText(NOTOSERIF_18_FONT_ID, SIDE_PADDING, headerY - 4, headword.c_str(), true, EpdFontFamily::BOLD);
#else
  renderer.drawText(UI_12_FONT_ID, SIDE_PADDING, headerY, headword.c_str(), true, EpdFontFamily::BOLD);
#endif
  if (totalPages > 1) renderer.drawText(UI_10_FONT_ID, width - SIDE_PADDING - counterWidth, headerY, counter);
  if (hasTabs()) {
    drawTabs(DICT_VARIANT == 3 ? sheet.top + sheet.height - FOOTER_HEIGHT : sheet.top + SHEET_PADDING + HEADER_HEIGHT);
  }
#endif

  // Body: two-pass draw inside a prewarm scope (same pattern as the reader's
  // renderContents) so SD-card font glyphs load from SD in one batch instead
  // of one on-demand overflow read per character on every page turn.
  const int fontId = DICT_VARIANT ? BODY_FONT_ID : SETTINGS.getReaderFontId();
  const int bodyStartY = sheet.top + SHEET_PADDING + headerHeight();
  auto* fcm = renderer.getFontCacheManager();
  auto scope = fcm->createPrewarmScope();
  drawBody(fontId, SIDE_PADDING, bodyStartY);  // scan pass: records codepoints only
  scope.endScanAndPrewarm();
  drawBody(fontId, SIDE_PADDING, bodyStartY);

  renderer.displayBuffer();
}
