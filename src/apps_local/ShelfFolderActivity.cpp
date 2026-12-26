#include "ShelfFolderActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "../MappedInputManager.h"
#include "../components/GermanText.h"
#include "../components/TabBar.h"
#include "../components/TouchChrome.h"
#include "../components/UITheme.h"
#include "../fontIds.h"
#include "Shelf.h"
#include "ShelfScreen.h"
#include "player/PlayerName.h"

namespace {

constexpr int kRowHeight = 60;
constexpr int kSide = 20;
constexpr int kInset = 18;
constexpr int kSectionHeight = 40;
constexpr int kPagerHeight = 40;

tabbar::Tab tabFor(const int folder) { return folder == 0 ? tabbar::Tab::Games : tabbar::Tab::Apps; }

// „WIFI SCANNER“ -> „WiFi Scanner“. Kurzwörter behalten ihre Schreibweise.
void displayName(const char* title, char* out, const size_t size) {
  static constexpr const char* kKeep[] = {"AP",  "BLE", "DNS",  "HID",  "HTTP", "OTP",  "OUI",  "PIN", "QR",
                                          "RSS", "SD",  "SSID", "TOTP", "USB",  "WiFi", "mDNS", "XKCD"};
  size_t used = 0;
  while (*title != '\0' && used + 1 < size) {
    const size_t length = strcspn(title, " ");
    char word[32];
    snprintf(word, sizeof(word), "%.*s", static_cast<int>(length), title);
    const char* shown = nullptr;
    for (const char* keep : kKeep) {
      if (strcasecmp(word, keep) == 0) shown = keep;
    }
    if (shown == nullptr) {
      for (size_t i = 1; word[i] != '\0'; ++i) {
        // Nach & beginnt ein neues Wort (D&Diagrams).
        if (word[i - 1] != '&' && word[i] >= 'A' && word[i] <= 'Z') word[i] = static_cast<char>(word[i] - 'A' + 'a');
      }
      shown = word;
    }
    used += static_cast<size_t>(snprintf(out + used, size - used, "%s%s", used > 0 ? " " : "", shown));
    title += length;
    while (*title == ' ') ++title;
  }
  if (size > 0) out[std::min(used, size - 1)] = '\0';
}

}  // namespace

std::unique_ptr<Activity> ShelfFolderActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                      const int folderIndex, const int category) {
  return makeUniqueNoThrow<ShelfFolderActivity>(renderer, mappedInput, folderIndex, category);
}

void ShelfFolderActivity::onEnter() {
  Activity::onEnter();
  const shelf::Folder& self = shelf::folders()[folder];
  if (category >= self.categoryCount) category = -1;
  page = 0;
  if (category >= 0) {
    // Auf der Seite landen, die den zuletzt geöffneten Eintrag zeigt.
    const int resume = shelf::resumeRowIn(folder);
    int position = 0;
    for (int i = 0; i < resume && i < self.count; ++i) {
      if (self.items[i].category == category) ++position;
    }
    const int perPage = std::max(1, (renderer.getScreenHeight() - UITheme::getInstance().getMetrics().headerHeight -
                                     tabbar::kHeight - kPagerHeight - 16) /
                                        kRowHeight);
    page = position / std::min(perPage, kMaxRows);
  }
  requestUpdate();
}

int ShelfFolderActivity::itemsInCategory() const {
  const shelf::Folder& self = shelf::folders()[folder];
  int total = 0;
  for (int i = 0; i < self.count; ++i) {
    if (self.items[i].category == category) ++total;
  }
  return total;
}

void ShelfFolderActivity::showCategory(const int next) {
  RenderLock lock(*this);
  category = next;
  page = 0;
  rowCount = 0;
  requestUpdate();
}

void ShelfFolderActivity::showPage(const int next) {
  const int pages = shelfui::pageCountFor(itemsInCategory(), rowsPerPage);
  const int target = shelfui::pageStepClamped(page, pages, next);
  if (target == page) return;
  RenderLock lock(*this);
  page = target;
  rowCount = 0;
  requestUpdate();
}

void ShelfFolderActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (category >= 0) {
      showCategory(-1);
    } else {
      shelf::leave(renderer, mappedInput);
    }
    return;
  }

  if (tabbar::handle(renderer, mappedInput, tabFor(folder))) return;

  if (category >= 0) {
    const auto swipe = mappedInput.wasSwipe();
    if (swipe == MappedInputManager::SwipeDir::Up || mappedInput.wasReleased(MappedInputManager::Button::Down) ||
        mappedInput.wasReleased(MappedInputManager::Button::Right)) {
      showPage(1);
      return;
    }
    if (swipe == MappedInputManager::SwipeDir::Down || mappedInput.wasReleased(MappedInputManager::Button::Up) ||
        mappedInput.wasReleased(MappedInputManager::Button::Left)) {
      showPage(-1);
      return;
    }
  }

  int x = 0;
  int y = 0;
  if (!mappedInput.wasScreenTapped(x, y)) return;
  for (int i = 0; i < rowCount; ++i) {
    const Row row = rows[i];
    if (y < row.top || y >= row.top + kRowHeight) continue;
    switch (row.kind) {
      case Kind::Item:
        shelf::openItem(folder, row.index, renderer, mappedInput);
        return;
      case Kind::Category:
        showCategory(row.index);
        return;
      case Kind::Player:
        shelf::openPlayer(renderer, mappedInput);
        return;
    }
  }
}

int ShelfFolderActivity::drawSection(const int y, const char* title) const {
  // Die Handschrift kennt nur lateinische Zeichen (UTF-8-Startbytes unter 0xCE).
  bool latin = true;
  for (const char* c = title; *c != '\0'; c++) latin = latin && static_cast<uint8_t>(*c) < 0xCE;
  if (GfxRenderer::isSketchStyle() && latin) {
    renderer.drawText(SKETCH_LABEL_FONT_ID, kSide + kInset, y + 6, title, true);
  } else {
    renderer.drawText(SMALL_FONT_ID, kSide + kInset, y + 14, title, true, EpdFontFamily::BOLD);
  }
  return y + kSectionHeight;
}

void ShelfFolderActivity::drawCard(const int y, const int rowTotal) const {
  if (rowTotal <= 0) return;
  const int width = renderer.getScreenWidth() - 2 * kSide;
  renderer.drawRoundedRect(kSide, y, width, rowTotal * kRowHeight, 2, 16, true);
  for (int i = 1; i < rowTotal; ++i) {
    renderer.drawLine(kSide + kInset, y + i * kRowHeight, kSide + width - 1, y + i * kRowHeight, true);
  }
}

void ShelfFolderActivity::addRow(const int y, const Kind kind, const int index, const char* label,
                                 const freeink::Icon* icon, const int count) {
  if (rowCount >= kMaxRows) return;
  rows[rowCount++] = Row{static_cast<int16_t>(y), kind, static_cast<int16_t>(index)};

  const int right = renderer.getScreenWidth() - kSide - 16;
  const int midY = y + kRowHeight / 2;
  int textX = kSide + kInset;
  if (icon != nullptr) {
    tabbar::drawIcon(renderer, *icon, textX, midY - icon->h / 2);
    textX += icon->w + 14;
  }

  // Pfeil nach rechts: die Zeile führt eine Ebene tiefer.
  renderer.drawLine(right - 7, midY - 7, right, midY, 2, true);
  renderer.drawLine(right, midY, right - 7, midY + 7, 2, true);

  int textRight = right - 20;
  if (count >= 0) {
    char number[8];
    snprintf(number, sizeof(number), "%d", count);
    textRight -= renderer.getTextWidth(UI_10_FONT_ID, number);
    renderer.drawText(UI_10_FONT_ID, textRight, midY - renderer.getLineHeight(UI_10_FONT_ID) / 2, number);
    textRight -= 12;
  }
  const auto shown = renderer.truncatedText(UI_10_FONT_ID, label, textRight - textX);
  renderer.drawText(UI_10_FONT_ID, textX, midY - renderer.getLineHeight(UI_10_FONT_ID) / 2, shown.c_str());
}

void ShelfFolderActivity::drawOverview(int y) {
  const shelf::Folder& self = shelf::folders()[folder];
  char name[32];

  int recent[2] = {};
  const int recentCount = shelf::recentItems(folder, recent, 2);
  if (recentCount > 0) {
    y = drawSection(y, folder == 0 ? tr(STR_RECENTLY_PLAYED) : tr(STR_RECENTLY_USED));
    drawCard(y, recentCount);
    for (int i = 0; i < recentCount; ++i) {
      displayName(self.items[recent[i]].title, name, sizeof(name));
      addRow(y, Kind::Item, recent[i], uiText(name), self.items[recent[i]].icon, -1);
      y += kRowHeight;
    }
  }

  y = drawSection(y, tr(STR_CATEGORIES));
  drawCard(y, self.categoryCount);
  for (int c = 0; c < self.categoryCount; ++c) {
    int total = 0;
    for (int i = 0; i < self.count; ++i) {
      if (self.items[i].category == c) ++total;
    }
    addRow(y, Kind::Category, c, I18N.get(self.categories[c].title), self.categories[c].icon, total);
    y += kRowHeight;
  }

  // Der Gerätename für das Spiel zu zweit; die Zeile führt zu PLAYER.
  if (self.showsDeviceName) {
    y += 16;
    drawCard(y, 1);
    char label[64];
    snprintf(label, sizeof(label), "%s: %s", tr(STR_PROFILE), player::name());
    addRow(y, Kind::Player, 0, label, nullptr, -1);
  }
}

void ShelfFolderActivity::drawCategory(int y) {
  const shelf::Folder& self = shelf::folders()[folder];
  const int total = itemsInCategory();
  const int bottom = renderer.getScreenHeight() - tabbar::kHeight;
  rowsPerPage = std::min(kMaxRows, std::max(1, (bottom - y - kPagerHeight) / kRowHeight));
  const int pages = shelfui::pageCountFor(total, rowsPerPage);
  if (page >= pages) page = pages - 1;

  const int first = shelfui::rowForPage(page, rowsPerPage);
  const int shown = std::min(rowsPerPage, total - first);
  drawCard(y, shown);
  char name[32];
  int position = 0;
  for (int i = 0; i < self.count; ++i) {
    if (self.items[i].category != category) continue;
    if (position >= first && position < first + shown) {
      displayName(self.items[i].title, name, sizeof(name));
      addRow(y, Kind::Item, i, uiText(name), self.items[i].icon, -1);
      y += kRowHeight;
    }
    ++position;
  }

  if (pages > 1) {
    char counter[16];
    snprintf(counter, sizeof(counter), "%d / %d", page + 1, pages);
    renderer.drawCenteredText(SMALL_FONT_ID, bottom - kPagerHeight + 10, counter);
  }
}

void ShelfFolderActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const shelf::Folder& self = shelf::folders()[folder];
  renderer.clearScreen();
  rowCount = 0;

  touchchrome::rootScreen = category < 0;
  const char* title = category < 0 ? shelf::folderTitle(folder) : I18N.get(self.categories[category].title);
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight}, title);

  const int top = metrics.topPadding + metrics.headerHeight;
  if (category < 0) {
    drawOverview(top);
  } else {
    drawCategory(top + 8);
  }
  tabbar::draw(renderer, tabFor(folder));
  renderer.displayBuffer();
}
