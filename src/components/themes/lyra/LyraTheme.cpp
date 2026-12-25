#include "LyraTheme.h"

#include <BoardConfig.h>
#include <GfxRenderer.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <I18n.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

#include "../../icons/shelfIcons.h"  // fork-local seam
#include "RecentBooksStore.h"
#include "components/GermanText.h"
#include "components/TouchChrome.h"
#include "components/UITheme.h"
#include "components/icons/book.h"
#include "components/icons/book24.h"
#include "components/icons/bookmark.h"
#include "components/icons/cover.h"
#include "components/icons/file24.h"
#include "components/icons/folder.h"
#include "components/icons/folder24.h"
#include "components/icons/hotspot.h"
#include "components/icons/image24.h"
#include "components/icons/library.h"
#include "components/icons/recent.h"
#include "components/icons/settings2.h"
#include "components/icons/text24.h"
#include "components/icons/transfer.h"
#include "components/icons/wifi.h"
#include "fontIds.h"

// Internal constants
namespace {
constexpr int hPaddingInSelection = 14;
constexpr int cornerRadius = 14;
constexpr int cardStroke = 2;
constexpr int selectionMarkWidth = 5;
constexpr int topHintButtonY = 345;
constexpr int maxListValueWidth = 200;
constexpr int mainMenuIconSize = 32;
constexpr int listIconSize = 24;
constexpr int mainMenuColumns = 2;
int coverWidth = 0;

bool showSelectionMark() { return !gpio.hasTouch() || touchchrome::keyNavigation; }

const uint8_t* iconForName(UIIcon icon, int size) {
  if (size == 24) {
    switch (icon) {
      case UIIcon::Folder:
        return Folder24Icon;
      case UIIcon::Text:
        return Text24Icon;
      case UIIcon::Image:
        return Image24Icon;
      case UIIcon::Book:
        return Book24Icon;
      case UIIcon::File:
        return File24Icon;
      default:
        return nullptr;
    }
  } else if (size == 32) {
    switch (icon) {
      case UIIcon::Folder:
        return FolderIcon;
      case UIIcon::Book:
        return BookIcon;
      case UIIcon::Recent:
        return RecentIcon;
      case UIIcon::Settings:
        return Settings2Icon;
      // fork-local seam: the shelf's two folders. Same generator, same format
      // and the same 32px as every icon above.
      case UIIcon::Games:
        return ShelfGamesIcon;
      case UIIcon::Apps:
        return ShelfAppsIcon;
      case UIIcon::Transfer:
        return TransferIcon;
      case UIIcon::Library:
        return LibraryIcon;
      case UIIcon::Wifi:
        return WifiIcon;
      case UIIcon::Hotspot:
        return HotspotIcon;
      case UIIcon::Bookmark:
        return BookmarkIcon;
      default:
        return nullptr;
    }
  }
  return nullptr;
}
}  // namespace

void LyraTheme::drawHeader(const GfxRenderer& renderer, Rect rect, const char* title, const char* subtitle) const {
  const auto& m = LyraMetrics::values;
  title = uiText(title);
  renderer.fillRect(rect.x, rect.y, rect.width, rect.height, false);
  renderer.drawSketchGuides(rect.y + 36, rect.y + rect.height - 4);

  // Statuszeile: Akku rechts oben.
  const bool showPercentage =
      SETTINGS.hideBatteryPercentage != CrossPointSettings::HIDE_BATTERY_PERCENTAGE::HIDE_ALWAYS;
  int batteryX = rect.x + rect.width - m.headerSidePadding - m.batteryWidth;
  if (showPercentage) {
    char percent[8];
    snprintf(percent, sizeof(percent), "%u%%", static_cast<unsigned>(powerManager.getBatteryPercentage()));
    batteryX -= batteryPercentSpacing + renderer.getTextWidth(SMALL_FONT_ID, percent);
  }
  drawBatteryLeft(renderer, Rect{batteryX, rect.y + 8, m.batteryWidth, m.batteryHeight}, showPercentage);

  const int titleBandTop = rect.y + 34;
  const int titleBandHeight = std::max(0, rect.height - 34);
  // Zusatztext steht in der Statuszeile neben dem Akku, damit die Überschrift
  // die volle Breite behält.
  if (subtitle != nullptr && subtitle[0] != '\0') {
    const auto value = renderer.truncatedText(SMALL_FONT_ID, subtitle, rect.width / 2 - m.headerSidePadding);
    renderer.drawText(SMALL_FONT_ID,
                      batteryX - hPaddingInSelection - renderer.getTextWidth(SMALL_FONT_ID, value.c_str()), rect.y + 6,
                      value.c_str());
  }

  // „‹ Zurück“ oben links, auf jedem Bildschirm mit Überschrift.
  if (title != nullptr && gpio.hasTouch() && !touchchrome::rootScreen) {
    const int tipX = rect.x + m.headerSidePadding;
    const int midY = rect.y + 6 + renderer.getLineHeight(UI_10_FONT_ID) / 2;
    renderer.drawLine(tipX + 9, midY - 9, tipX, midY, 3, true);
    renderer.drawLine(tipX, midY, tipX + 9, midY + 9, 3, true);
    // Manche Übersetzungen beginnen mit „« “; den Pfeil zeichnen wir selbst.
    const char* back = tr(STR_BACK);
    if (strncmp(back, "\xC2\xAB ", 3) == 0) back += 3;
    renderer.drawText(UI_10_FONT_ID, tipX + 18, rect.y + 6, back);
    touchchrome::headerBackShown = true;
  }

  if (title == nullptr) return;
  const int titleX = rect.x + m.headerSidePadding;
  const int maxWidth = rect.width - 2 * m.headerSidePadding;
  // Große Überschrift, solange sie ganz passt; sonst die kleinere Stufe.
  int fontId = UI_LARGE_FONT_ID;
  if (titleBandHeight < renderer.getLineHeight(UI_LARGE_FONT_ID) ||
      renderer.getTextWidth(UI_LARGE_FONT_ID, title, EpdFontFamily::BOLD) > maxWidth) {
    fontId = GfxRenderer::isSketchStyle() ? SKETCH_LONG_TITLE_FONT_ID : UI_12_FONT_ID;
  }
  const auto shown = renderer.truncatedText(fontId, title, maxWidth, EpdFontFamily::BOLD);
  const int titleY = titleBandTop + (titleBandHeight - renderer.getLineHeight(fontId)) / 2;
  renderer.drawText(fontId, titleX, titleY, shown.c_str(), true, EpdFontFamily::BOLD);
  if (GfxRenderer::isSketchStyle()) {
    // Unterstreichung mit leicht ansteigendem Federstrich.
    const int lineY = std::min(titleY + renderer.getLineHeight(fontId), rect.y + rect.height - 3);
    const int endX = titleX + renderer.getTextWidth(fontId, shown.c_str(), EpdFontFamily::BOLD) + 14;
    const int lineEnd = std::min(endX, rect.x + rect.width - 1);
    renderer.drawLine(titleX - 6, lineY + 1, lineEnd, lineY - 3, 3, true);
    renderer.drawLine(titleX + 4, lineY + 6, lineEnd - 20, lineY + 3, true);
  }
}

void LyraTheme::fillBatteryIcon(const GfxRenderer& renderer, Rect rect, uint16_t percentage) const {
  const bool charging = gpio.isUsbConnected();

  if (charging) {
    // Solid fill when charging so lightning bolt is visible
    renderer.fillRect(rect.x + 2, rect.y + 2, rect.width - 5, rect.height - 4);
    drawBatteryLightningBolt(renderer, rect.x + 4, rect.y + 2);
  } else {
    if (percentage > 10) {
      renderer.fillRect(rect.x + 2, rect.y + 2, 3, rect.height - 4);
    }
    if (percentage > 40) {
      renderer.fillRect(rect.x + 6, rect.y + 2, 3, rect.height - 4);
    }
    if (percentage > 70) {
      renderer.fillRect(rect.x + 10, rect.y + 2, 3, rect.height - 4);
    }
  }
}

void LyraTheme::drawSubHeader(const GfxRenderer& renderer, Rect rect, const char* label, const char* rightLabel) const {
  int currentX = rect.x + LyraMetrics::values.contentSidePadding;
  int rightSpace = LyraMetrics::values.contentSidePadding;
  if (rightLabel) {
    auto truncatedRightLabel =
        renderer.truncatedText(SMALL_FONT_ID, rightLabel, maxListValueWidth, EpdFontFamily::REGULAR);
    int rightLabelWidth = renderer.getTextWidth(SMALL_FONT_ID, truncatedRightLabel.c_str());
    renderer.drawText(SMALL_FONT_ID, rect.x + rect.width - LyraMetrics::values.contentSidePadding - rightLabelWidth,
                      rect.y + 7, truncatedRightLabel.c_str());
    rightSpace += rightLabelWidth + hPaddingInSelection;
  }

  auto truncatedLabel = renderer.truncatedText(
      UI_10_FONT_ID, label, rect.width - LyraMetrics::values.contentSidePadding - rightSpace, EpdFontFamily::REGULAR);
  renderer.drawText(UI_10_FONT_ID, currentX, rect.y + 6, truncatedLabel.c_str(), true, EpdFontFamily::REGULAR);

  renderer.drawLine(rect.x, rect.y + rect.height - 1, rect.x + rect.width - 1, rect.y + rect.height - 1, true);
}

namespace {
// Lage eines Segments: Textbreite plus gleicher Anteil am restlichen Platz.
// Zeichnen und Treffertest nutzen dieselbe Rechnung.
void tabSegment(const GfxRenderer& renderer, const Rect& rect, const std::vector<TabInfo>& tabs, size_t wanted,
                int& left, int& width) {
  const int inner = rect.width - 2 * LyraMetrics::values.contentSidePadding;
  int textTotal = 0;
  for (const auto& tab : tabs) textTotal += renderer.getTextWidth(UI_10_FONT_ID, tab.label, EpdFontFamily::BOLD);
  const int spare = std::max(0, inner - textTotal) / static_cast<int>(tabs.size());
  left = rect.x + LyraMetrics::values.contentSidePadding;
  for (size_t i = 0; i < tabs.size(); i++) {
    width = renderer.getTextWidth(UI_10_FONT_ID, tabs[i].label, EpdFontFamily::BOLD) + spare;
    if (i == wanted) return;
    left += width;
  }
}
}  // namespace

void LyraTheme::drawTabBar(const GfxRenderer& renderer, Rect rect, const std::vector<TabInfo>& tabs,
                           bool selected) const {
  if (tabs.empty()) return;
  const int x = rect.x + LyraMetrics::values.contentSidePadding;
  const int width = rect.width - 2 * LyraMetrics::values.contentSidePadding;
  const int height = rect.height - 4;
  renderer.drawRoundedRect(x, rect.y, width, height, selected ? 4 : cardStroke, cornerRadius, true);

  for (size_t i = 0; i < tabs.size(); i++) {
    int left = 0;
    int segment = 0;
    tabSegment(renderer, rect, tabs, i, left, segment);
    if (tabs[i].selected) {
      renderer.fillRoundedRect(left + 4, rect.y + 4, segment - 8, height - 8, cornerRadius - 4, Color::Black);
    }
    const auto style = tabs[i].selected ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const int textWidth = renderer.getTextWidth(UI_10_FONT_ID, tabs[i].label, style);
    renderer.drawText(UI_10_FONT_ID, left + (segment - textWidth) / 2,
                      rect.y + (height - renderer.getLineHeight(UI_10_FONT_ID)) / 2, tabs[i].label, !tabs[i].selected,
                      style);
  }
}

bool LyraTheme::tabIndexFromPoint(const GfxRenderer& renderer, const Rect rect, const std::vector<TabInfo>& tabs,
                                  const int x, const int y, int& index) const {
  if (tabs.empty() || y < rect.y || y >= rect.y + rect.height) {
    return false;
  }
  for (size_t i = 0; i < tabs.size(); i++) {
    int left = 0;
    int width = 0;
    tabSegment(renderer, rect, tabs, i, left, width);
    if (x >= left && x < left + width) {
      index = static_cast<int>(i);
      return true;
    }
  }
  return false;
}

int LyraTheme::getListRowStep(bool hasSubtitle) const {
  int rowHeight = (hasSubtitle) ? LyraMetrics::values.listWithSubtitleRowHeight : LyraMetrics::values.listRowHeight;
  return rowHeight;
}

int LyraTheme::getListPageItems(int contentHeight, bool hasSubtitle) const {
  const int rowStep = getListRowStep(hasSubtitle);
  if (rowStep <= 0) return 1;
  return std::max(1, contentHeight / rowStep);
}

void LyraTheme::drawList(const GfxRenderer& renderer, Rect rect, int itemCount, int selectedIndex,
                         const std::function<std::string(int index)>& rowTitle,
                         const std::function<std::string(int index)>& rowSubtitle,
                         const std::function<UIIcon(int index)>& rowIcon,
                         const std::function<std::string(int index)>& rowValue, bool highlightValue,
                         const std::function<bool(int index)>& rowDimmed) const {
  int rowHeight =
      (rowSubtitle != nullptr) ? LyraMetrics::values.listWithSubtitleRowHeight : LyraMetrics::values.listRowHeight;
  int pageItems = rowHeight > 0 ? std::max(1, rect.height / rowHeight) : 1;

  const int totalPages = (itemCount + pageItems - 1) / pageItems;
  if (totalPages > 1) {
    const int scrollAreaHeight = rect.height;

    // Draw scroll bar
    const int scrollBarHeight = (scrollAreaHeight * pageItems) / itemCount;
    const int currentPage = selectedIndex / pageItems;
    const int scrollBarY = rect.y + ((scrollAreaHeight - scrollBarHeight) * currentPage) / (totalPages - 1);
    const int scrollBarX = rect.x + rect.width - LyraMetrics::values.scrollBarRightOffset;
    renderer.drawLine(scrollBarX, rect.y, scrollBarX, rect.y + scrollAreaHeight, true);
    renderer.fillRect(scrollBarX - LyraMetrics::values.scrollBarWidth, scrollBarY, LyraMetrics::values.scrollBarWidth,
                      scrollBarHeight, true);
  }

  // Gruppierte Liste: ein abgerundeter Rahmen, Trennlinien dazwischen. Die
  // Auswahl der Seitentasten ist ein schmaler Balken am linken Rand.
  const int contentWidth =
      rect.width -
      (totalPages > 1 ? (LyraMetrics::values.scrollBarWidth + LyraMetrics::values.scrollBarRightOffset) : 0);
  const int cardX = rect.x + LyraMetrics::values.contentSidePadding;
  const int cardWidth = contentWidth - LyraMetrics::values.contentSidePadding * 2;
  const int firstRow = selectedIndex < 0 ? 0 : selectedIndex / pageItems * pageItems;
  const int shownRows = std::min(pageItems, itemCount - firstRow);
  if (shownRows > 0) {
    renderer.drawRoundedRect(cardX, rect.y, cardWidth, shownRows * rowHeight, cardStroke, cornerRadius, true);
    for (int row = 1; row < shownRows; row++) {
      renderer.drawLine(cardX + hPaddingInSelection, rect.y + row * rowHeight, cardX + cardWidth - 1,
                        rect.y + row * rowHeight, true);
    }
  }
  if (selectedIndex >= 0 && showSelectionMark()) {
    renderer.fillRect(cardX + 5, rect.y + selectedIndex % pageItems * rowHeight + 12, selectionMarkWidth,
                      rowHeight - 24, true);
  }

  int textX = rect.x + LyraMetrics::values.contentSidePadding + hPaddingInSelection;
  int textWidth = contentWidth - LyraMetrics::values.contentSidePadding * 2 - hPaddingInSelection * 2;
  int iconSize;
  if (rowIcon != nullptr) {
    iconSize = (rowSubtitle != nullptr) ? mainMenuIconSize : listIconSize;
    textX += iconSize + hPaddingInSelection;
    textWidth -= iconSize + hPaddingInSelection;
  }

  // Draw all items
  const int pageStartIndex = firstRow;
  touchchrome::listPageItems = pageItems;
  touchchrome::listTop = rect.y;
  touchchrome::listRowStep = rowHeight;
  touchchrome::listFirst = firstRow;
  touchchrome::listRows = std::min(itemCount - firstRow, pageItems);
  const int titleLine = renderer.getLineHeight(UI_10_FONT_ID);
  const int subtitleLine = renderer.getLineHeight(SMALL_FONT_ID);
  const int titleY = rowSubtitle != nullptr ? (rowHeight - titleLine - subtitleLine) / 2 : (rowHeight - titleLine) / 2;
  for (int i = pageStartIndex; i < itemCount && i < pageStartIndex + pageItems; i++) {
    const int itemY = rect.y + (i % pageItems) * rowHeight;
    int rowTextWidth = textWidth;

    // Draw name
    int valueWidth = 0;
    std::string valueText = "";
    if (rowValue != nullptr) {
      valueText = rowValue(i);
      valueText = renderer.truncatedText(UI_10_FONT_ID, valueText.c_str(), maxListValueWidth);
      valueWidth = renderer.getTextWidth(UI_10_FONT_ID, valueText.c_str()) + hPaddingInSelection;
      rowTextWidth -= valueWidth;
    }

    auto itemName = rowTitle(i);
    if (!touchchrome::literalRows) itemName = std::string(uiText(itemName.c_str()));
    auto item = renderer.truncatedText(UI_10_FONT_ID, itemName.c_str(), rowTextWidth);
    renderer.drawText(UI_10_FONT_ID, textX, itemY + titleY, item.c_str(), true);

    // Apply checkerboard dither to create gray text effect for dimmed items
    if (rowDimmed && rowDimmed(i)) {
      const int titleWidth = renderer.getTextWidth(UI_10_FONT_ID, item.c_str());
      const int lineH = renderer.getLineHeight(UI_10_FONT_ID);
      for (int py = itemY + titleY; py < itemY + titleY + lineH; py++)
        for (int px = textX; px < textX + titleWidth; px++)
          if ((px + py) % 2 == 0) renderer.drawPixel(px, py, false);
    }

    if (rowIcon != nullptr) {
      UIIcon icon = rowIcon(i);
      const uint8_t* iconBitmap = iconForName(icon, iconSize);
      if (iconBitmap != nullptr) {
        renderer.drawIcon(iconBitmap, rect.x + LyraMetrics::values.contentSidePadding + hPaddingInSelection,
                          itemY + (rowHeight - iconSize) / 2, iconSize);
      }
    }

    if (rowSubtitle != nullptr) {
      // Draw subtitle
      std::string subtitleText = rowSubtitle(i);
      if (!touchchrome::literalRows) subtitleText = std::string(uiText(subtitleText.c_str()));
      auto subtitle = renderer.truncatedText(SMALL_FONT_ID, subtitleText.c_str(), rowTextWidth);
      renderer.drawText(SMALL_FONT_ID, textX, itemY + titleY + titleLine, subtitle.c_str(), true);
    }

    // Draw value
    if (!valueText.empty()) {
      if (i == selectedIndex && highlightValue) {
        renderer.fillRoundedRect(cardX + cardWidth - valueWidth - hPaddingInSelection - 8, itemY + 8,
                                 valueWidth + hPaddingInSelection, rowHeight - 16, cornerRadius - 4, Color::Black);
      }

      const int valueY = itemY + (rowHeight - titleLine) / 2;
      renderer.drawText(UI_10_FONT_ID, rect.x + contentWidth - LyraMetrics::values.contentSidePadding - valueWidth,
                        valueY, valueText.c_str(), !(i == selectedIndex && highlightValue));
    }
  }
}

namespace {
bool isOneOf(const char* label, std::initializer_list<const char*> words) {
  return std::any_of(words.begin(), words.end(), [label](const char* word) { return strcmp(label, word) == 0; });
}

// Zurück, Auswählen und Auf/Ab sind auf Touch-Geräten Gesten: Zurück steht in
// der Kopfzeile (oder Wischen vom linken Rand), Auswählen ist der Tipp auf die
// Zeile, Auf/Ab ist Wischen. Nur echte Aktionen bleiben als Schaltfläche.
bool isGestureLabel(int slot, const char* label) {
  if (slot == 0) {
    return touchchrome::headerBackShown &&
           isOneOf(label, {tr(STR_BACK), tr(STR_EXIT), "Back", "\xC2\xAB Back", "Exit", "\xC2\xAB Exit"});
  }
  if (slot == 1) return isOneOf(label, {tr(STR_SELECT), "Select", "Press"});
  return isOneOf(label,
                 {tr(STR_DIR_UP), tr(STR_DIR_DOWN), "^", "v", "Up", "Down", "Nav", "Pg Up", "Pg Dn", "PgUp", "PgDn"});
}

void drawHintCapsules(GfxRenderer& renderer, const char* const (&labels)[4]) {
  const GfxRenderer::Orientation original = renderer.getOrientation();
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);

  const int pageHeight = renderer.getScreenHeight();
  constexpr int buttonWidth = 80;
  constexpr int bandHeight = LyraMetrics::values.buttonHintsHeight;
  constexpr int capsuleHeight = bandHeight - 6;
  // Nach der Panelbreite: das 528 px breite X3 bekommt mehr Abstand.
  constexpr int narrow[] = {58, 146, 254, 342};
  constexpr int wide[] = {65, 157, 291, 383};
  const int* positions = renderer.getScreenWidth() >= 528 ? wide : narrow;

  for (int i = 0; i < 4; i++) {
    if (labels[i] == nullptr || labels[i][0] == '\0') continue;
    if (gpio.hasTouch() && isGestureLabel(i, labels[i])) {
      if (i >= 2) touchchrome::swipeScrolls = true;
      touchchrome::capsules[i].hidden = true;
      continue;
    }
    const int top = pageHeight - bandHeight;
    auto& capsule = touchchrome::capsules[i];
    capsule.x = positions[i];
    capsule.y = top;
    capsule.width = buttonWidth;
    capsule.height = capsuleHeight;
    renderer.fillRoundedRect(positions[i], top, buttonWidth, capsuleHeight, capsuleHeight / 2, Color::White);
    renderer.drawRoundedRect(positions[i], top, buttonWidth, capsuleHeight, cardStroke, capsuleHeight / 2, true);
    BaseTheme::drawHintLabel(renderer, SMALL_FONT_ID, uiText(labels[i]), positions[i], buttonWidth, top, capsuleHeight,
                             (capsuleHeight - renderer.getLineHeight(SMALL_FONT_ID)) / 2);
  }

  renderer.setOrientation(original);
}
}  // namespace

void LyraTheme::drawButtonHints(GfxRenderer& renderer, const char* btn1, const char* btn2, const char* btn3,
                                const char* btn4) const {
  if (BoardConfig::hasTouch()) {
    return;
  }
  const char* const labels[] = {btn1, btn2, btn3, btn4};
  drawHintCapsules(renderer, labels);
}

void LyraTheme::drawButtonHintsAlways(GfxRenderer& renderer, const char* btn1, const char* btn2, const char* btn3,
                                      const char* btn4) const {
  const char* const labels[] = {btn1, btn2, btn3, btn4};
  drawHintCapsules(renderer, labels);
}

void LyraTheme::drawSideButtonHints(const GfxRenderer& renderer, const char* topBtn, const char* bottomBtn) const {
  if (BoardConfig::hasTouch()) {
    return;
  }

  const int screenWidth = renderer.getScreenWidth();
  constexpr int buttonWidth = LyraMetrics::values.sideButtonHintsWidth;  // Width on screen (height when rotated)
  constexpr int buttonHeight = 78;                                       // Height on screen (width when rotated)
  constexpr int buttonMargin = 0;

  if (gpio.hasEdgeSideButtons()) {
    // Edge-button layout (X3, X4 Pro): Up on left side, Down on right side, positioned higher
    constexpr int x3ButtonY = 155;

    if (topBtn != nullptr && topBtn[0] != '\0') {
      renderer.drawRoundedRect(buttonMargin, x3ButtonY, buttonWidth, buttonHeight, 1, cornerRadius, false, true, false,
                               true, true);
      const int textWidth = renderer.getTextWidth(SMALL_FONT_ID, topBtn);
      renderer.drawTextRotated90CW(SMALL_FONT_ID, buttonMargin, x3ButtonY + (buttonHeight + textWidth) / 2, topBtn);
    }

    if (bottomBtn != nullptr && bottomBtn[0] != '\0') {
      const int rightX = screenWidth - buttonWidth;
      renderer.drawRoundedRect(rightX, x3ButtonY, buttonWidth, buttonHeight, 1, cornerRadius, true, false, true, false,
                               true);
      const int textWidth = renderer.getTextWidth(SMALL_FONT_ID, bottomBtn);
      renderer.drawTextRotated90CW(SMALL_FONT_ID, rightX, x3ButtonY + (buttonHeight + textWidth) / 2, bottomBtn);
    }
  } else {
    // X4 layout: Both buttons stacked on right side
    const char* labels[] = {topBtn, bottomBtn};
    const int x = screenWidth - buttonWidth;

    if (topBtn != nullptr && topBtn[0] != '\0') {
      renderer.drawRoundedRect(x, topHintButtonY, buttonWidth, buttonHeight, 1, cornerRadius, true, false, true, false,
                               true);
    }

    if (bottomBtn != nullptr && bottomBtn[0] != '\0') {
      renderer.drawRoundedRect(x, topHintButtonY + buttonHeight + 5, buttonWidth, buttonHeight, 1, cornerRadius, true,
                               false, true, false, true);
    }

    for (int i = 0; i < 2; i++) {
      if (labels[i] != nullptr && labels[i][0] != '\0') {
        const int y = topHintButtonY + (i * buttonHeight) + 5;
        const int textWidth = renderer.getTextWidth(SMALL_FONT_ID, labels[i]);
        renderer.drawTextRotated90CW(SMALL_FONT_ID, x, y + (buttonHeight + textWidth) / 2, labels[i]);
      }
    }
  }
}

void LyraTheme::drawRecentBookCover(GfxRenderer& renderer, Rect rect, const std::vector<RecentBook>& recentBooks,
                                    const int selectorIndex, bool& coverRendered, bool& coverBufferStored,
                                    bool& bufferRestored, std::function<bool()> storeCoverBuffer) const {
  const int tileWidth = rect.width - 2 * LyraMetrics::values.contentSidePadding;
  const int tileHeight = rect.height;
  const int tileY = rect.y;
  const bool hasContinueReading = !recentBooks.empty();
  if (coverWidth == 0) {
    coverWidth = LyraMetrics::values.homeCoverHeight * 0.6;
  }

  // Draw book card regardless, fill with message based on `hasContinueReading`
  // Draw cover image as background if available (inside the box)
  // Only load from SD on first render, then use stored buffer
  if (hasContinueReading) {
    RecentBook book = recentBooks[0];
    if (!coverRendered) {
      std::string coverPath = book.coverBmpPath;
      bool hasCover = true;
      int tileX = LyraMetrics::values.contentSidePadding;
      if (coverPath.empty()) {
        hasCover = false;
      } else {
        const std::string coverBmpPath = UITheme::getCoverThumbPath(coverPath, LyraMetrics::values.homeCoverHeight);

        // First time: load cover from SD and render
        HalFile file;
        if (Storage.openFileForRead("HOME", coverBmpPath, file)) {
          Bitmap bitmap(file);
          if (bitmap.parseHeaders() == BmpReaderError::Ok) {
            coverWidth = bitmap.getWidth();
            renderer.drawBitmap(bitmap, tileX + hPaddingInSelection, tileY + hPaddingInSelection, coverWidth,
                                LyraMetrics::values.homeCoverHeight);
          } else {
            hasCover = false;
          }
          file.close();
        }
      }

      // Draw either way
      renderer.drawRect(tileX + hPaddingInSelection, tileY + hPaddingInSelection, coverWidth,
                        LyraMetrics::values.homeCoverHeight, true);

      if (!hasCover) {
        // Render empty cover
        renderer.fillRect(tileX + hPaddingInSelection,
                          tileY + hPaddingInSelection + (LyraMetrics::values.homeCoverHeight / 3), coverWidth,
                          2 * LyraMetrics::values.homeCoverHeight / 3, true);
        renderer.drawIcon(CoverIcon, tileX + hPaddingInSelection + 24, tileY + hPaddingInSelection + 24, 32);
      }

      coverBufferStored = storeCoverBuffer();
      coverRendered = coverBufferStored;  // Only consider it rendered if we successfully stored the buffer
    }

    bool bookSelected = (selectorIndex == 0);

    int tileX = LyraMetrics::values.contentSidePadding;
    int textWidth = tileWidth - 2 * hPaddingInSelection - LyraMetrics::values.verticalSpacing - coverWidth;

    if (bookSelected && GfxRenderer::isSketchStyle()) {
      // Skizze: gezeichneter Rahmen statt Grauraster.
      renderer.drawRect(tileX, tileY, tileWidth, LyraMetrics::values.homeCoverHeight + 2 * hPaddingInSelection, 2,
                        true);
    } else if (bookSelected) {
      // Draw selection box
      renderer.fillRoundedRect(tileX, tileY, tileWidth, hPaddingInSelection, cornerRadius, true, true, false, false,
                               Color::LightGray);
      renderer.fillRectDither(tileX, tileY + hPaddingInSelection, hPaddingInSelection,
                              LyraMetrics::values.homeCoverHeight, Color::LightGray);
      renderer.fillRectDither(tileX + hPaddingInSelection + coverWidth, tileY + hPaddingInSelection,
                              tileWidth - hPaddingInSelection - coverWidth, LyraMetrics::values.homeCoverHeight,
                              Color::LightGray);
      renderer.fillRoundedRect(tileX, tileY + LyraMetrics::values.homeCoverHeight + hPaddingInSelection, tileWidth,
                               hPaddingInSelection, cornerRadius, false, false, true, true, Color::LightGray);
    }

    auto titleLines = renderer.wrappedText(UI_12_FONT_ID, book.title.c_str(), textWidth, 3, EpdFontFamily::BOLD);

    auto author = renderer.truncatedText(UI_10_FONT_ID, book.author.c_str(), textWidth);
    const int titleLineHeight = renderer.getLineHeight(UI_12_FONT_ID);
    const int titleBlockHeight = titleLineHeight * static_cast<int>(titleLines.size());
    const int authorHeight = book.author.empty() ? 0 : (renderer.getLineHeight(UI_10_FONT_ID) * 3 / 2);
    // Skizze: Fortschritt in ganzen Prozent, sobald der Reader einen Stand gespeichert hat.
    int percent = -1;
    const size_t slash = book.coverBmpPath.rfind('/');
    if (GfxRenderer::isSketchStyle() && slash != std::string::npos) {
      uint8_t value = 0;
      HalFile file;
      if (Storage.openFileForRead("HOME", book.coverBmpPath.substr(0, slash) + "/percent.bin", file) &&
          file.read(&value, 1) == 1 && value <= 100) {
        percent = value;
      }
    }
    constexpr int PROGRESS_HEIGHT = 56;
    const int totalBlockHeight = titleBlockHeight + authorHeight + (percent >= 0 ? PROGRESS_HEIGHT : 0);
    int titleY = tileY + tileHeight / 2 - totalBlockHeight / 2;
    const int textX = tileX + hPaddingInSelection + coverWidth + LyraMetrics::values.verticalSpacing;
    for (const auto& line : titleLines) {
      renderer.drawText(UI_12_FONT_ID, textX, titleY, line.c_str(), true, EpdFontFamily::BOLD);
      titleY += titleLineHeight;
    }
    if (!book.author.empty()) {
      titleY += renderer.getLineHeight(UI_10_FONT_ID) / 2;
      renderer.drawText(UI_10_FONT_ID, textX, titleY, author.c_str(), true);
    }

    if (percent >= 0) {
      const int barWidth = tileX + tileWidth - textX - 2 * hPaddingInSelection;
      const int barY = tileY + tileHeight / 2 - totalBlockHeight / 2 + titleBlockHeight + authorHeight + 18;
      renderer.drawLine(textX, barY, textX + barWidth, barY, 2, true);
      renderer.drawLine(textX, barY + 13, textX + barWidth, barY + 13, 2, true);
      renderer.fillRect(textX, barY - 3, 2, 20, true);
      renderer.fillRect(textX + barWidth - 1, barY - 3, 2, 20, true);
      renderer.sketchHatch(textX, barY + 2, barWidth * percent / 100, 11, 5, true);
      char label[8];
      snprintf(label, sizeof(label), "%d %%", percent);
      renderer.drawText(SMALL_FONT_ID, textX + barWidth - renderer.getTextWidth(SMALL_FONT_ID, label), barY + 20,
                        label);
    }
  } else {
    drawEmptyRecents(renderer, rect);
  }
}

void LyraTheme::drawEmptyRecents(const GfxRenderer& renderer, const Rect rect) const {
  constexpr int padding = 48;
  renderer.drawText(UI_12_FONT_ID, rect.x + padding,
                    rect.y + rect.height / 2 - renderer.getLineHeight(UI_12_FONT_ID) - 2, tr(STR_NO_OPEN_BOOK), true,
                    EpdFontFamily::BOLD);
  renderer.drawText(UI_10_FONT_ID, rect.x + padding, rect.y + rect.height / 2 + 2, tr(STR_START_READING), true);
}

void LyraTheme::drawButtonMenu(GfxRenderer& renderer, Rect rect, int buttonCount, int selectedIndex,
                               const std::function<std::string(int index)>& buttonLabel,
                               const std::function<UIIcon(int index)>& rowIcon, const int rowSpacing) const {
  // -1 means "use this theme's own spacing"; HomeActivity passes a tighter
  // value when seven rows would otherwise not fit.
  const int spacing = rowSpacing >= 0 ? rowSpacing : LyraMetrics::values.menuSpacing;
  const int rowHeight = LyraMetrics::values.menuRowHeight;
  const int x = rect.x + LyraMetrics::values.contentSidePadding;
  const int width = rect.width - LyraMetrics::values.contentSidePadding * 2;
  const int step = rowHeight + spacing;
  if (spacing == 0 && buttonCount > 0) {
    renderer.drawRoundedRect(x, rect.y, width, buttonCount * rowHeight, cardStroke, cornerRadius, true);
  }

  for (int i = 0; i < buttonCount; ++i) {
    const int y = rect.y + i * step;
    if (spacing > 0) {
      renderer.drawRoundedRect(x, y, width, rowHeight, cardStroke, cornerRadius, true);
    } else if (i > 0) {
      renderer.drawLine(x + 18, y, x + width - 1, y, true);
    }
    if (selectedIndex == i && showSelectionMark()) {
      renderer.fillRect(x + 5, y + 12, selectionMarkWidth, rowHeight - 24, true);
    }

    const std::string label = buttonLabel(i);
    int textX = x + 18;
    const int textY = y + (rowHeight - renderer.getLineHeight(UI_12_FONT_ID)) / 2;
    if (rowIcon != nullptr) {
      const uint8_t* bitmap = iconForName(rowIcon(i), mainMenuIconSize);
      if (bitmap != nullptr) {
        renderer.drawIcon(bitmap, textX, y + (rowHeight - mainMenuIconSize) / 2, mainMenuIconSize);
        textX += mainMenuIconSize + hPaddingInSelection;
      }
    }
    renderer.drawText(UI_12_FONT_ID, textX, textY, label.c_str(), true);

    // Pfeil nach rechts: die Zeile führt eine Ebene tiefer.
    const int tipX = x + width - 18;
    const int midY = y + rowHeight / 2;
    renderer.drawLine(tipX - 7, midY - 7, tipX, midY, 2, true);
    renderer.drawLine(tipX, midY, tipX - 7, midY + 7, 2, true);
  }
}
