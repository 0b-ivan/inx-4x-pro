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
// Sheet layout, top to bottom: grabber, headword and close cross, segmented
// tab control, body, page dots.
constexpr int SIDE_PADDING = 24;
constexpr int SHEET_PADDING = 8;
constexpr int SHEET_BORDER = 3;
constexpr int SHEET_RADIUS = 18;
constexpr int HEADER_HEIGHT = 72;
constexpr int TAB_HEIGHT = 54;
constexpr int SEGMENT_HEIGHT = 42;
constexpr int FOOTER_HEIGHT = 22;
constexpr int CLOSE_SIZE = 18;
constexpr int CLOSE_HIT_WIDTH = 80;
constexpr int DOT_SIZE = 10;
constexpr int DOT_STEP = 18;
constexpr int MAX_DOTS = 9;  // longer definitions show "n/m" instead

// Which reading fonts are built in differs between builds (others live on the
// SD card), so take the preferred cut only when it is registered.
int builtinOr(const GfxRenderer& renderer, const int preferred, const int fallback) {
  return renderer.getFontMap().count(preferred) ? preferred : fallback;
}

// Smaller than the reading text where possible, so more of an entry fits.
int plainBodyFontId(const GfxRenderer& renderer) {
  return builtinOr(renderer, NOTOSERIF_12_FONT_ID,
                   builtinOr(renderer, NOTOSERIF_14_FONT_ID, SETTINGS.getReaderFontId()));
}

int sheetTitleFontId(const GfxRenderer& renderer) {
  return builtinOr(renderer, NOTOSERIF_18_FONT_ID, builtinOr(renderer, NOTOSERIF_14_FONT_ID, UI_12_FONT_ID));
}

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

// Segmented control: one outlined pill, the active dictionary filled.
void DictionaryDefinitionActivity::drawTabs(const int top) const {
  const int width = renderer.getScreenWidth() - 2 * SIDE_PADDING;
  const int count = static_cast<int>(tabs.labels.size());
  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  renderer.drawRoundedRect(SIDE_PADDING, top, width, SEGMENT_HEIGHT, 2, 12, true);
  for (int i = 0; i < count; i++) {
    const int x = SIDE_PADDING + i * width / count;
    const int w = SIDE_PADDING + (i + 1) * width / count - x;
    const bool active = i == tabs.active;
    if (active) renderer.fillRoundedRect(x + 4, top + 4, w - 8, SEGMENT_HEIGHT - 8, 9, Color::Black);
    const char* label = tabs.labels[i].c_str();
    const int textWidth = renderer.getTextWidth(UI_10_FONT_ID, label);
    renderer.drawText(UI_10_FONT_ID, x + (w - textWidth) / 2, top + (SEGMENT_HEIGHT - lineHeight) / 2, label, !active);
  }
}

// The sheet with rounded corners on the edge that faces the page.
void DictionaryDefinitionActivity::drawFrame() const {
  const int width = renderer.getScreenWidth();
  const bool fromBottom = sheet.top > 0;
  renderer.fillRect(0, sheet.top, width, sheet.height, false);
  // Overshooting the screen edge hides the other two corners and that side of the border.
  const int overshoot = SHEET_RADIUS + SHEET_BORDER;
  renderer.drawRoundedRect(0, fromBottom ? sheet.top : -overshoot, width, sheet.height + overshoot, SHEET_BORDER,
                           SHEET_RADIUS, fromBottom, fromBottom, !fromBottom, !fromBottom, true);
  if (fromBottom && GfxRenderer::isSketchStyle()) renderer.sketchHatch(0, sheet.top - 9, width, 8, 6, true);
  if (fromBottom) renderer.fillRoundedRect(width / 2 - 30, sheet.top + 10, 60, 5, 2, Color::Black);
}

void DictionaryDefinitionActivity::drawPageDots() const {
  if (totalPages <= 1) return;
  const int width = renderer.getScreenWidth();
  const int y = sheet.top + sheet.height - 18;
  if (totalPages > MAX_DOTS) {
    char counter[16];
    snprintf(counter, sizeof(counter), "%d/%d", currentPage + 1, totalPages);
    const int counterWidth = renderer.getTextWidth(UI_10_FONT_ID, counter);
    renderer.drawText(UI_10_FONT_ID, (width - counterWidth) / 2, y - 8, counter);
    return;
  }
  int x = (width - (totalPages - 1) * DOT_STEP - DOT_SIZE) / 2;
  for (int i = 0; i < totalPages; i++, x += DOT_STEP) {
    if (i == currentPage) {
      renderer.fillRoundedRect(x, y, DOT_SIZE, DOT_SIZE, DOT_SIZE / 2, Color::Black);
    } else {
      renderer.drawRoundedRect(x, y, DOT_SIZE, DOT_SIZE, 2, DOT_SIZE / 2, true);
    }
  }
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

  const int fontId = plainBodyFontId(renderer);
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
  // Pulling the bottom sheet down from its first page puts it away.
  if (swipe == MappedInputManager::SwipeDir::Down && sheet.top > 0 && currentPage == 0) {
    finish();
    return;
  }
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
    // The close cross sits at the right of the headword.
    const int tabTop = sheet.top + SHEET_PADDING + HEADER_HEIGHT;
    if (ty < tabTop - 8 && tx >= renderer.getScreenWidth() - CLOSE_HIT_WIDTH) {
      finish();
      return;
    }
    if (hasTabs() && ty >= tabTop - 8 && ty < tabTop + TAB_HEIGHT) {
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
  drawFrame();

  const int closeX = width - SIDE_PADDING - CLOSE_SIZE;
  const int closeY = sheet.top + 34;
  renderer.drawLine(closeX, closeY, closeX + CLOSE_SIZE, closeY + CLOSE_SIZE, 3, true);
  renderer.drawLine(closeX + CLOSE_SIZE, closeY, closeX, closeY + CLOSE_SIZE, 3, true);
  const int titleFontId = GfxRenderer::isSketchStyle() ? UI_LARGE_FONT_ID : sheetTitleFontId(renderer);
  const std::string title =
      renderer.truncatedText(titleFontId, headword.c_str(), closeX - SIDE_PADDING - 16, EpdFontFamily::BOLD);
  renderer.drawText(titleFontId, SIDE_PADDING, sheet.top + 22, title.c_str(), true, EpdFontFamily::BOLD);

  if (hasTabs()) drawTabs(sheet.top + SHEET_PADDING + HEADER_HEIGHT);
  drawPageDots();

  // Body: two-pass draw inside a prewarm scope (same pattern as the reader's
  // renderContents) so SD-card font glyphs load from SD in one batch instead
  // of one on-demand overflow read per character on every page turn.
  // Styled pages were laid out with the reader font, so they are drawn with it.
  const int fontId = pages.empty() ? plainBodyFontId(renderer) : SETTINGS.getReaderFontId();
  const int bodyStartY = sheet.top + SHEET_PADDING + headerHeight();
  auto* fcm = renderer.getFontCacheManager();
  auto scope = fcm->createPrewarmScope();
  drawBody(fontId, SIDE_PADDING, bodyStartY);  // scan pass: records codepoints only
  scope.endScanAndPrewarm();
  drawBody(fontId, SIDE_PADDING, bodyStartY);

  renderer.displayBuffer();
}
