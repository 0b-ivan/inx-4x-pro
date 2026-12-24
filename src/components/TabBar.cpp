#include "TabBar.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include "../activities/Activity.h"
#include "../activities/ActivityManager.h"
#include "../apps_local/Shelf.h"
#include "MappedInputManager.h"
#include "fontIds.h"
#include "icons/uiIcons.h"

namespace tabbar {

namespace {
constexpr int kTabs = 4;
constexpr int kPillWidth = 64;
constexpr int kPillHeight = 36;
}  // namespace

void drawIcon(const GfxRenderer& renderer, const freeink::Icon& icon, const int x, const int y, const bool black) {
  const int rowBytes = (icon.w + 7) / 8;
  // Skizze: Zeilen und Spalten leicht versetzt, damit Symbole wie von Hand gezogen wirken.
  const bool sketch = GfxRenderer::isSketchStyle();
  constexpr int WAVE[] = {0, 1, 0, -1};
  for (int row = 0; row < icon.h; row++) {
    for (int col = 0; col < icon.w; col++) {
      // Bit 0 ist Tinte.
      if ((icon.bits[row * rowBytes + col / 8] & (0x80 >> (col % 8))) == 0) {
        const int dx = sketch ? WAVE[(row / 5 + x) & 3] : 0;
        const int dy = sketch ? WAVE[(col / 7 + y) & 3] : 0;
        renderer.drawPixel(x + col + dx, y + row + dy, black);
      }
    }
  }
}

void draw(const GfxRenderer& renderer, const Tab selected) {
  const int width = renderer.getScreenWidth();
  const int top = renderer.getScreenHeight() - kHeight;
  renderer.fillRect(0, top, width, kHeight, false);
  renderer.fillRect(0, top, width, 2, true);
  if (GfxRenderer::isSketchStyle()) {
    renderer.drawLine(0, top, width - 1, top, true);
    renderer.drawLine(0, top + 5, width - 1, top + 5, true);
  }

  const freeink::Icon* const icons[kTabs] = {&icon_tab_read_28, &icon_tab_games_28, &icon_tab_apps_28,
                                             &icon_tab_settings_28};
  const char* const labels[kTabs] = {tr(STR_TAB_READ), tr(STR_GAMES), tr(STR_APPS), tr(STR_SETTINGS_TITLE)};
  const int slot = width / kTabs;
  for (int i = 0; i < kTabs; i++) {
    const bool here = i == static_cast<int>(selected);
    const int centre = slot * i + slot / 2;
    const int pillTop = top + 14;
    if (here) {
      renderer.fillRoundedRect(centre - kPillWidth / 2, pillTop, kPillWidth, kPillHeight, kPillHeight / 2,
                               Color::Black);
    }
    drawIcon(renderer, *icons[i], centre - icons[i]->w / 2, pillTop + (kPillHeight - icons[i]->h) / 2, !here);
    const auto style = here ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const auto label = renderer.truncatedText(SMALL_FONT_ID, labels[i], slot - 4, style);
    renderer.drawText(SMALL_FONT_ID, centre - renderer.getTextWidth(SMALL_FONT_ID, label.c_str(), style) / 2,
                      pillTop + kPillHeight + 4, label.c_str(), true, style);
  }
}

bool handle(GfxRenderer& renderer, MappedInputManager& mappedInput, const Tab current) {
  int x = 0;
  int y = 0;
  if (!mappedInput.wasScreenTapped(x, y) || y < renderer.getScreenHeight() - kHeight) return false;
  int index = x / (renderer.getScreenWidth() / kTabs);
  if (index < 0) index = 0;
  if (index >= kTabs) index = kTabs - 1;
  const Tab tab = static_cast<Tab>(index);
  // Spiele und Apps reagieren auch auf den eigenen Reiter: aus einer Kategorie
  // zurück zur Übersicht.
  if (tab == current && (tab == Tab::Read || tab == Tab::Settings)) return false;
  switch (tab) {
    case Tab::Read:
      activityManager.goHome();
      break;
    case Tab::Games:
      shelf::openFolder(0, renderer, mappedInput);
      break;
    case Tab::Apps:
      shelf::openFolder(1, renderer, mappedInput);
      break;
    case Tab::Settings:
      activityManager.goToSettings();
      break;
  }
  return true;
}

}  // namespace tabbar
