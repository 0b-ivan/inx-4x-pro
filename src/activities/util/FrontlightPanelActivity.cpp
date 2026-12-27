#include "FrontlightPanelActivity.h"

#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalFrontlight.h>
#include <HalPowerManager.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "ReaderFontSizes.h"
#include "SdCardFontSystem.h"
#include "activities/ActivityManager.h"
#include "activities/settings/TextSettingsActivity.h"
#include "fontIds.h"
#include "util/DictionaryRegistry.h"

namespace fui = freeink::ui;

namespace {
enum Action : fui::ActionId {
  ACTION_TAB = 1,
  ACTION_BRIGHTNESS,
  ACTION_WARMTH,
  ACTION_BRIGHTNESS_STEP,
  ACTION_WARMTH_STEP,
  ACTION_PRESET,
  ACTION_LIGHT,
  ACTION_NIGHT_MODE,
  ACTION_FONT_SIZE,
  ACTION_ORIENTATION,
  ACTION_DICTIONARY,
  ACTION_MARK_TERMS,
  ACTION_TEXT_SETTINGS,
  ACTION_REFRESH,
  ACTION_SLEEP_TIMEOUT,
  ACTION_TRANSFER,
  ACTION_SETTINGS,
  ACTION_BOOK_NAV,
};

struct Preset {
  StrId label;
  uint8_t brightness;
  uint8_t warmth;
};
constexpr Preset PRESETS[] = {
    {StrId::STR_PRESET_DAY, 35, 15}, {StrId::STR_PRESET_EVENING, 30, 60}, {StrId::STR_PRESET_NIGHT, 6, 90}};

constexpr StrId ORIENTATIONS[] = {StrId::STR_PORTRAIT, StrId::STR_LANDSCAPE_CW, StrId::STR_ORIENTATION_INVERTED,
                                  StrId::STR_LANDSCAPE_CCW};

constexpr int BUTTON_BRIGHTNESS_STEP = 5;
constexpr int SHEET_HEIGHT = 504;
// Im Querformat (480 px hoch) stehen die beiden Schalter nebeneinander.
constexpr int SHEET_HEIGHT_COMPACT = 448;
constexpr int SHEET_BORDER = 3;
constexpr int SHEET_RADIUS = 22;
constexpr int CONTENT_WIDTH = 432;
constexpr int CONTENT_WIDTH_COMPACT = 600;
constexpr int SEGMENT_TOP = 52;
constexpr int SEGMENT_HEIGHT = 48;
constexpr int CONTENT_TOP = 116;
constexpr int ROW_HEIGHT = 56;
constexpr int BUTTON_HEIGHT = 46;
constexpr int STEP_SIZE = 52;
constexpr int STEPPER_BUTTON = 48;
constexpr int STEPPER_VALUE = 84;
constexpr int TOGGLE_WIDTH = 56;
constexpr int TOGGLE_HEIGHT = 30;

uint8_t percentFromPermille(const int16_t permille) {
  return static_cast<uint8_t>(std::clamp((static_cast<int>(permille) * 100 + 500) / 1000, 0, 100));
}

fui::Rect makeRect(const int x, const int y, const int width, const int height) {
  return fui::Rect{static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(width),
                   static_cast<int16_t>(height)};
}

void drawCentred(const GfxRenderer& renderer, const int fontId, const fui::Rect& rect, const char* text,
                 const bool black) {
  const auto clipped = renderer.truncatedText(fontId, text, rect.width - 8);
  const int width = renderer.getTextWidth(fontId, clipped.c_str());
  renderer.drawText(fontId, rect.x + (rect.width - width) / 2,
                    rect.y + (rect.height - renderer.getLineHeight(fontId)) / 2, clipped.c_str(), black);
}
}  // namespace

FrontlightPanelActivity::FrontlightPanelActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("FrontlightPanel", renderer, mappedInput), UiAppHost(renderer) {}

FrontlightPanelActivity::ReaderLayout FrontlightPanelActivity::currentLayout() {
  return ReaderLayout{SETTINGS.fontPointSize,         SETTINGS.fontFamily,         SETTINGS.orientation,
                      SETTINGS.lineSpacing,           SETTINGS.paragraphAlignment, SETTINGS.screenMargin,
                      SETTINGS.extraParagraphSpacing, SETTINGS.hyphenationEnabled, SETTINGS.embeddedStyle,
                      SETTINGS.focusReadingEnabled,   SETTINGS.textAntiAliasing,   SETTINGS.imageRendering,
                      SETTINGS.sdFontFamilyName};
}

void FrontlightPanelActivity::onEnter() {
  Activity::onEnter();

  brightness = Frontlight.brightness();
  warmth = Frontlight.warmth();
  lightOn = Frontlight.isOn();
  lightOnChanged = false;
  settingsChanged = false;
  layoutOnEnter = currentLayout();
  bookOpen = activityManager.isBookOpen();
  hasBookNav = activityManager.bookNavInfoBelow(nav);
  fontSizes = readerFontPointSizes(&sdFontSystem.registry(), SETTINGS.sdFontFamilyName);

  std::vector<DictionaryEntry> found;
  DictionaryRegistry::discover(found);
  dictionaries.clear();
  dictionaries.reserve(found.size());
  for (const auto& entry : found) dictionaries.push_back(entry.name);

  resetUi();
  app.setScreen(&FrontlightPanelActivity::panelScreen, this);
  requestUpdate();
}

void FrontlightPanelActivity::onExit() {
  // Helligkeit und Wärme werden beim Start immer aus SETTINGS geladen, ein
  // Unterschied ist also eine echte Änderung. Für lightOn siehe lightOnChanged.
  const bool lightChanged = SETTINGS.frontlightBrightness != brightness || SETTINGS.frontlightWarmth != warmth ||
                            (lightOnChanged && SETTINGS.frontlightOn != (lightOn ? 1 : 0));
  if (lightChanged) {
    SETTINGS.frontlightBrightness = brightness;
    SETTINGS.frontlightWarmth = warmth;
    if (lightOnChanged) SETTINGS.frontlightOn = lightOn ? 1 : 0;
  }
  if (lightChanged || settingsChanged) SETTINGS.saveToFile();
  if (!(currentLayout() == layoutOnEnter)) activityManager.notifyReaderSettingsChanged();
  Activity::onExit();
}

// Ohne app.on(): FreeInkApp fasst nur sechs Handler, deshalb verteilt loop() selbst.
void FrontlightPanelActivity::onAction(const fui::ActionEvent& event) {
  switch (event.action) {
    case ACTION_TAB:
      tab = static_cast<Tab>(event.value);
      break;
    case ACTION_BRIGHTNESS:
      if (event.dragPermille < 0) return;
      brightness = percentFromPermille(event.dragPermille);
      Frontlight.setBrightness(brightness);
      if (!lightOn) setLight(true);
      break;
    case ACTION_WARMTH:
      if (event.dragPermille < 0) return;
      warmth = percentFromPermille(event.dragPermille);
      Frontlight.setWarmth(warmth);
      break;
    case ACTION_BRIGHTNESS_STEP:
      adjustBrightness(event.value);
      break;
    case ACTION_WARMTH_STEP:
      adjustWarmth(event.value);
      break;
    case ACTION_PRESET:
      applyPreset(event.value);
      break;
    case ACTION_LIGHT:
      setLight(!lightOn);
      break;
    case ACTION_NIGHT_MODE:
      SETTINGS.screenInverted = !SETTINGS.screenInverted;
      settingsChanged = true;
      break;
    case ACTION_FONT_SIZE:
      stepFontSize(event.value);
      break;
    case ACTION_ORIENTATION:
      // Wirkt erst beim Schließen, das Blatt bleibt so lange stehen.
      SETTINGS.orientation = (SETTINGS.orientation + 1) % CrossPointSettings::ORIENTATION_COUNT;
      settingsChanged = true;
      break;
    case ACTION_DICTIONARY:
      cycleDictionary();
      break;
    case ACTION_MARK_TERMS:
      SETTINGS.markTerms = !SETTINGS.markTerms;
      settingsChanged = true;
      break;
    case ACTION_TEXT_SETTINGS:
      startActivityForResult(std::make_unique<TextSettingsActivity>(renderer, mappedInput, &sdFontSystem.registry(),
                                                                    TextSettingsActivity::Tab::Family),
                             [this](const ActivityResult&) { close(); });
      return;
    case ACTION_REFRESH: {
      RenderLock lock;
      renderer.displayBuffer(HalDisplay::HALF_REFRESH);
      return;
    }
    case ACTION_SLEEP_TIMEOUT:
      stepSleepTimeout(event.value);
      break;
    case ACTION_TRANSFER:
      activityManager.goToFileTransfer();
      return;
    case ACTION_SETTINGS:
      activityManager.goToSettings();
      return;
    case ACTION_BOOK_NAV:
      navigate(static_cast<BookNav>(event.value));
      return;
    default:
      return;
  }
  requestUpdate();
}

void FrontlightPanelActivity::navigate(const BookNav target) {
  activityManager.requestBookNavBelow(target);
  close();
}

void FrontlightPanelActivity::setLight(const bool on) {
  lightOn = on;
  lightOnChanged = true;
  Frontlight.setOn(on);
}

void FrontlightPanelActivity::adjustBrightness(const int delta) {
  const auto next = static_cast<uint8_t>(std::clamp(static_cast<int>(brightness) + delta, 0, 100));
  if (next == brightness) return;
  brightness = next;
  Frontlight.setBrightness(brightness);
  if (!lightOn) setLight(true);
  requestUpdate();
}

void FrontlightPanelActivity::adjustWarmth(const int delta) {
  const auto next = static_cast<uint8_t>(std::clamp(static_cast<int>(warmth) + delta, 0, 100));
  if (next == warmth) return;
  warmth = next;
  Frontlight.setWarmth(warmth);
  requestUpdate();
}

void FrontlightPanelActivity::applyPreset(const int index) {
  brightness = PRESETS[index].brightness;
  warmth = PRESETS[index].warmth;
  Frontlight.setBrightness(brightness);
  Frontlight.setWarmth(warmth);
  setLight(true);
}

void FrontlightPanelActivity::stepFontSize(const int delta) {
  if (fontSizes.empty()) return;
  const uint8_t current = snapToNearestPointSize(fontSizes, SETTINGS.fontPointSize);
  const auto it = std::find(fontSizes.begin(), fontSizes.end(), current);
  const int next =
      std::clamp(static_cast<int>(it - fontSizes.begin()) + delta, 0, static_cast<int>(fontSizes.size()) - 1);
  if (fontSizes[next] == SETTINGS.fontPointSize) return;
  // Ein Größenwechsel lädt die SD-Schrift neu und ersetzt, was der Render-Task
  // gerade lesen könnte.
  RenderLock lock;
  SETTINGS.fontPointSize = fontSizes[next];
  sdFontSystem.ensureLoaded(renderer);
  settingsChanged = true;
}

void FrontlightPanelActivity::stepSleepTimeout(const int delta) {
  const int current = SETTINGS.sleepTimeoutMinutes;
  const int step = (delta > 0 ? current >= 10 : current > 10) ? 5 : 1;
  const int next = std::clamp(current + delta * step, static_cast<int>(CrossPointSettings::MIN_SLEEP_TIMEOUT_MINUTES),
                              static_cast<int>(CrossPointSettings::MAX_SLEEP_TIMEOUT_MINUTES));
  if (next == current) return;
  SETTINGS.sleepTimeoutMinutes = static_cast<uint8_t>(next);
  settingsChanged = true;
}

// Index 0 ist "keins"; ein gespeicherter Ordner, den es nicht mehr gibt, zählt auch so.
const char* FrontlightPanelActivity::dictionaryLabel() const {
  for (const auto& name : dictionaries) {
    if (strncmp(name.c_str(), SETTINGS.dictionaryName, sizeof(SETTINGS.dictionaryName) - 1) == 0) return name.c_str();
  }
  return tr(STR_NONE_OPT);
}

void FrontlightPanelActivity::cycleDictionary() {
  if (dictionaries.empty()) return;
  size_t next = 0;
  for (size_t i = 0; i < dictionaries.size(); i++) {
    if (strncmp(dictionaries[i].c_str(), SETTINGS.dictionaryName, sizeof(SETTINGS.dictionaryName) - 1) == 0) {
      next = i + 1;
      break;
    }
  }
  if (next >= dictionaries.size()) {
    SETTINGS.dictionaryName[0] = '\0';
  } else {
    snprintf(SETTINGS.dictionaryName, sizeof(SETTINGS.dictionaryName), "%s", dictionaries[next].c_str());
  }
  settingsChanged = true;
}

void FrontlightPanelActivity::close() { finish(); }

bool FrontlightPanelActivity::handleHomeGesture() {
  close();
  return true;
}

void FrontlightPanelActivity::loop() {
  const auto touch = routeTouch(mappedInput, false, /*routeHeld=*/true);
  if (touch.routed) {
    if (app.invalidated()) requestUpdate();
    if (touch) {
      if (touch.event.dragPermille >= 0) draggingSlider = true;
      onAction(touch.event);
      return;
    }
    if (touch.snap.touchReleased && !draggingSlider && touch.snap.touchY >= panelBottom) {
      close();
      return;
    }
  }
  if (draggingSlider) {
    if (!touch.snap.touchHeld) draggingSlider = false;
    return;
  }

  if (mappedInput.wasSwipe() == MappedInputManager::SwipeDir::Up ||
      mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    close();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    setLight(!lightOn);
    requestUpdate();
    return;
  }

  buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Left},
                                       [this] { adjustBrightness(-BUTTON_BRIGHTNESS_STEP); });
  buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Right},
                                       [this] { adjustBrightness(BUTTON_BRIGHTNESS_STEP); });
}

int FrontlightPanelActivity::sheetHeight() const {
  return renderer.getScreenHeight() < 600 ? SHEET_HEIGHT_COMPACT : SHEET_HEIGHT;
}

void FrontlightPanelActivity::panelScreen(UiScreen& screen, void* user) {
  static_cast<FrontlightPanelActivity*>(user)->buildPanelScreen(screen);
}

void FrontlightPanelActivity::buildPanelScreen(UiScreen& screen) {
  const bool compact = sheetHeight() == SHEET_HEIGHT_COMPACT;
  const int width = std::min(compact ? CONTENT_WIDTH_COMPACT : CONTENT_WIDTH, renderer.getScreenWidth() - 48);
  const int x = (renderer.getScreenWidth() - width) / 2;

  drawStatus(x, width);

  // Segmentschalter wie im Nachschlage-Blatt. "Lesen" gibt es nur mit offenem Buch.
  renderer.drawRoundedRect(x, SEGMENT_TOP, width, SEGMENT_HEIGHT, 2, 14, true);
  Tab tabs[4] = {Tab::Light};
  int tabCount = 1;
  if (hasBookNav) tabs[tabCount++] = Tab::Book;
  if (bookOpen) tabs[tabCount++] = Tab::Read;
  tabs[tabCount++] = Tab::Device;
  const int cell = width / tabCount;
  for (int i = 0; i < tabCount; i++) {
    const bool active = tabs[i] == tab;
    const fui::Rect rect = makeRect(x + cell * i, SEGMENT_TOP, cell, SEGMENT_HEIGHT);
    if (active) renderer.fillRoundedRect(rect.x + 4, rect.y + 4, cell - 8, SEGMENT_HEIGHT - 8, 10, Color::Black);
    const StrId label = tabs[i] == Tab::Light  ? StrId::STR_QUICK_TAB_LIGHT
                        : tabs[i] == Tab::Book ? StrId::STR_QUICK_TAB_BOOK
                        : tabs[i] == Tab::Read ? StrId::STR_TAB_READ
                                               : StrId::STR_QUICK_TAB_DEVICE;
    drawCentred(renderer, UI_10_FONT_ID, rect, I18N.get(label), !active);
    screen.frame().hit(rect, ACTION_TAB, static_cast<int16_t>(tabs[i]), fui::InputTouch);
  }

  switch (tab) {
    case Tab::Light:
      buildLightTab(screen, x, width, compact);
      break;
    case Tab::Book:
      buildBookTab(screen, x, width, compact);
      break;
    case Tab::Read:
      buildReadTab(screen, x, width, compact);
      break;
    case Tab::Device:
      buildDeviceTab(screen, x, width);
      break;
  }
}

void FrontlightPanelActivity::buildLightTab(UiScreen& screen, const int x, const int width, const bool compact) {
  int y = CONTENT_TOP;
  drawSlider(screen, x, y, width, tr(STR_BRIGHTNESS), brightness, ACTION_BRIGHTNESS, ACTION_BRIGHTNESS_STEP);
  y += 96;
  if (Frontlight.hasColorTemperature()) {
    drawSlider(screen, x, y, width, tr(STR_WARMTH), warmth, ACTION_WARMTH, ACTION_WARMTH_STEP);
  }
  y += 98;

  const int presetWidth = (width - 24) / 3;
  for (int i = 0; i < 3; i++) {
    const bool active = lightOn && brightness == PRESETS[i].brightness && warmth == PRESETS[i].warmth;
    drawButton(screen, makeRect(x + i * (presetWidth + 12), y, presetWidth, BUTTON_HEIGHT), I18N.get(PRESETS[i].label),
               active, ACTION_PRESET, static_cast<int16_t>(i));
  }
  y += BUTTON_HEIGHT + 8;

  const bool night = SETTINGS.screenInverted != 0;
  if (compact) {
    const int half = (width - 24) / 2;
    drawToggleRow(screen, makeRect(x, y, half, ROW_HEIGHT), tr(STR_FRONTLIGHT), lightOn, ACTION_LIGHT, false);
    drawToggleRow(screen, makeRect(x + half + 24, y, half, ROW_HEIGHT), tr(STR_NIGHT_MODE), night, ACTION_NIGHT_MODE,
                  false);
  } else {
    drawToggleRow(screen, makeRect(x, y, width, ROW_HEIGHT), tr(STR_FRONTLIGHT), lightOn, ACTION_LIGHT, true);
    drawToggleRow(screen, makeRect(x, y + ROW_HEIGHT, width, ROW_HEIGHT), tr(STR_NIGHT_MODE), night, ACTION_NIGHT_MODE,
                  false);
  }
}

void FrontlightPanelActivity::buildBookTab(UiScreen& screen, const int x, const int width, const bool compact) {
  const int rowHeight = compact ? ROW_HEIGHT - 8 : ROW_HEIGHT;
  int y = CONTENT_TOP;
  const auto chapter = renderer.truncatedText(UI_12_FONT_ID, nav.chapter.c_str(), width, EpdFontFamily::BOLD);
  renderer.drawText(UI_12_FONT_ID, x, y, chapter.c_str(), true, EpdFontFamily::BOLD);
  char line[64];
  snprintf(line, sizeof(line), "%s %d/%d  ·  %s%d %%", tr(STR_BOOK_PAGE), nav.page, nav.pageCount, tr(STR_BOOK_PREFIX),
           nav.percent);
  renderer.drawText(UI_10_FONT_ID, x, y + (compact ? 28 : 34), line);
  const int barY = y + (compact ? 54 : 66);
  renderer.fillRoundedRect(x, barY, width, 8, 4, Color::LightGray);
  renderer.fillRoundedRect(x, barY, std::max(8, width * nav.percent / 100), 8, 4, Color::Black);
  y += compact ? 68 : 84;

  const auto row = [&](const char* label, const BookNav target) {
    drawValueRow(screen, makeRect(x, y, width, rowHeight), label, nullptr, ACTION_BOOK_NAV, true,
                 static_cast<int16_t>(target));
    y += rowHeight;
  };
  row(tr(STR_SELECT_CHAPTER), BookNav::Contents);
  if (nav.hasBookmarks) row(tr(STR_BOOKMARKS), BookNav::Bookmarks);
  row(tr(STR_GO_TO_PERCENT), BookNav::Percent);
  if (nav.hasFootnotes) row(tr(STR_FOOTNOTES), BookNav::Footnotes);

  const int buttonY = sheetHeight() - BUTTON_HEIGHT - (compact ? 24 : 30);
  const int third = (width - 24) / 3;
  const StrId labels[3] = {StrId::STR_BOOK_PREV_CHAPTER, StrId::STR_BOOK_MARK, StrId::STR_BOOK_NEXT_CHAPTER};
  const BookNav targets[3] = {BookNav::PrevChapter, BookNav::ToggleBookmark, BookNav::NextChapter};
  for (int i = 0; i < 3; i++) {
    drawButton(screen, makeRect(x + i * (third + 12), buttonY, third, BUTTON_HEIGHT), I18N.get(labels[i]), false,
               ACTION_BOOK_NAV, static_cast<int16_t>(targets[i]));
  }
}

void FrontlightPanelActivity::buildReadTab(UiScreen& screen, const int x, const int width, const bool compact) {
  // Fünf Zeilen passen im Querformat nur mit flacheren Zeilen.
  const int rowHeight = compact ? ROW_HEIGHT - 8 : ROW_HEIGHT;
  int y = CONTENT_TOP;
  char size[8];
  snprintf(size, sizeof(size), "%u pt",
           static_cast<unsigned>(snapToNearestPointSize(fontSizes, SETTINGS.fontPointSize)));
  const fui::Rect sizeRow = makeRect(x, y, width, rowHeight);
  if (fontSizes.size() > 1) {
    drawStepRow(screen, sizeRow, tr(STR_FONT_SIZE), size, ACTION_FONT_SIZE, true);
  } else {
    // Ohne Schriften auf der SD-Karte gibt es nur eine Größe.
    drawRowLabel(sizeRow, tr(STR_FONT_SIZE), 80);
    renderer.drawText(UI_10_FONT_ID, sizeRow.x + width - 4 - renderer.getTextWidth(UI_10_FONT_ID, size),
                      sizeRow.y + (rowHeight - renderer.getLineHeight(UI_10_FONT_ID)) / 2, size);
    renderer.fillRect(x, y + rowHeight - 1, width, 1, true);
  }
  y += rowHeight;
  const uint8_t orientation = SETTINGS.orientation < CrossPointSettings::ORIENTATION_COUNT ? SETTINGS.orientation : 0;
  drawValueRow(screen, makeRect(x, y, width, rowHeight), tr(STR_ORIENTATION), I18N.get(ORIENTATIONS[orientation]),
               ACTION_ORIENTATION, true);
  y += rowHeight;
  drawValueRow(screen, makeRect(x, y, width, rowHeight), tr(STR_DICTIONARY), dictionaryLabel(), ACTION_DICTIONARY,
               true);
  y += rowHeight;
  drawToggleRow(screen, makeRect(x, y, width, rowHeight), tr(STR_MARK_TERMS), SETTINGS.markTerms != 0,
                ACTION_MARK_TERMS, true);
  y += rowHeight;
  drawValueRow(screen, makeRect(x, y, width, rowHeight), tr(STR_ALL_TEXT_SETTINGS), nullptr, ACTION_TEXT_SETTINGS,
               false);
  y += rowHeight + 8;
  drawButton(screen, makeRect(x, y, width, BUTTON_HEIGHT), tr(STR_FORCE_REFRESH), false, ACTION_REFRESH, 0);
}

void FrontlightPanelActivity::buildDeviceTab(UiScreen& screen, const int x, const int width) {
  int y = CONTENT_TOP;
  char value[16];
  if (SETTINGS.sleepTimeoutMinutes >= CrossPointSettings::SLEEP_TIMEOUT_NEVER_MINUTES) {
    snprintf(value, sizeof(value), "%s", tr(STR_NEVER));
  } else {
    snprintf(value, sizeof(value), "%u min", static_cast<unsigned>(SETTINGS.sleepTimeoutMinutes));
  }
  drawStepRow(screen, makeRect(x, y, width, ROW_HEIGHT), tr(STR_QUICK_SLEEP), value, ACTION_SLEEP_TIMEOUT, true);
  y += ROW_HEIGHT;
  drawValueRow(screen, makeRect(x, y, width, ROW_HEIGHT), tr(STR_FILE_TRANSFER), nullptr, ACTION_TRANSFER, true);
  y += ROW_HEIGHT;
  drawValueRow(screen, makeRect(x, y, width, ROW_HEIGHT), tr(STR_ALL_SETTINGS), nullptr, ACTION_SETTINGS, false);
}

void FrontlightPanelActivity::drawStatus(const int x, const int width) const {
  constexpr int y = 14;
  char time[9];
  if (halClock.isAvailable() &&
      halClock.formatTime(time, sizeof(time), SETTINGS.clockUtcOffsetQ, SETTINGS.clockFormat == 1)) {
    renderer.drawText(UI_10_FONT_ID, x, y, time, true, EpdFontFamily::BOLD);
  }

  const int percent = std::min<int>(powerManager.getBatteryPercentage(), 100);
  const int batteryX = x + width - 33;
  renderer.drawRoundedRect(batteryX, y + 5, 30, 15, 2, 3, true);
  renderer.fillRect(batteryX + 30, y + 9, 3, 7, true);
  renderer.fillRect(batteryX + 4, y + 9, 22 * percent / 100, 7, true);
  char label[8];
  snprintf(label, sizeof(label), "%d %%", percent);
  renderer.drawText(UI_10_FONT_ID, batteryX - 8 - renderer.getTextWidth(UI_10_FONT_ID, label), y, label);
}

void FrontlightPanelActivity::drawButton(UiScreen& screen, const fui::Rect& rect, const char* label, const bool filled,
                                         const fui::ActionId action, const int16_t value) {
  if (filled) {
    renderer.fillRoundedRect(rect.x, rect.y, rect.width, rect.height, 14, Color::Black);
  } else {
    renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 2, 14, true);
  }
  drawCentred(renderer, UI_10_FONT_ID, rect, label, !filled);
  screen.frame().hit(rect, action, value, fui::InputTouch);
}

void FrontlightPanelActivity::drawSlider(UiScreen& screen, const int x, const int y, const int width, const char* label,
                                         const uint8_t percent, const fui::ActionId dragAction,
                                         const fui::ActionId stepAction) {
  renderer.drawText(UI_10_FONT_ID, x, y, label);
  char value[8];
  snprintf(value, sizeof(value), "%u %%", static_cast<unsigned>(percent));
  renderer.drawText(UI_10_FONT_ID, x + width - renderer.getTextWidth(UI_10_FONT_ID, value), y, value);

  const int rowY = y + 28;
  drawButton(screen, makeRect(x, rowY, STEP_SIZE, STEP_SIZE), "-", false, stepAction, -1);
  drawButton(screen, makeRect(x + width - STEP_SIZE, rowY, STEP_SIZE, STEP_SIZE), "+", false, stepAction, 1);

  const int trackX = x + STEP_SIZE + 16;
  const int trackWidth = width - 2 * (STEP_SIZE + 16);
  const int knobX = trackX + trackWidth * percent / 100;
  if (GfxRenderer::isSketchStyle()) {
    // Gezeichnete Schiene mit schraffierter Füllung und offenem Knopf.
    renderer.drawLine(trackX, rowY + 19, trackX + trackWidth, rowY + 19, 2, true);
    renderer.drawLine(trackX, rowY + 32, trackX + trackWidth, rowY + 32, 2, true);
    renderer.drawLine(trackX, rowY + 16, trackX, rowY + 36, 2, true);
    renderer.drawLine(trackX + trackWidth, rowY + 16, trackX + trackWidth, rowY + 36, 2, true);
    renderer.sketchHatch(trackX, rowY + 20, knobX - trackX, 12, 5, true);
    renderer.fillRoundedRect(knobX - 14, rowY + 12, 28, 28, 14, Color::White);
    renderer.drawRoundedRect(knobX - 14, rowY + 12, 28, 28, 3, 14, true);
    renderer.drawRoundedRect(knobX - 13, rowY + 14, 28, 27, 1, 13, true);
    screen.frame().hit(makeRect(trackX, rowY, trackWidth, STEP_SIZE), dragAction, 0, fui::InputTouch | fui::InputDrag);
    return;
  }
  renderer.fillRoundedRect(trackX, rowY + 22, trackWidth, 8, 4, Color::LightGray);
  renderer.fillRoundedRect(trackX, rowY + 22, knobX - trackX, 8, 4, Color::Black);
  renderer.fillRoundedRect(knobX - 14, rowY + 12, 28, 28, 14, Color::Black);
  screen.frame().hit(makeRect(trackX, rowY, trackWidth, STEP_SIZE), dragAction, 0, fui::InputTouch | fui::InputDrag);
}

void FrontlightPanelActivity::drawRowLabel(const fui::Rect& row, const char* label, const int reserved) const {
  const auto clipped = renderer.truncatedText(UI_12_FONT_ID, label, row.width - reserved - 8);
  renderer.drawText(UI_12_FONT_ID, row.x + 4, row.y + (row.height - renderer.getLineHeight(UI_12_FONT_ID)) / 2,
                    clipped.c_str());
}

// value == nullptr zeichnet nur den Pfeil.
void FrontlightPanelActivity::drawValueRow(UiScreen& screen, const fui::Rect& row, const char* label, const char* value,
                                           const fui::ActionId action, const bool separator,
                                           const int16_t actionValue) {
  const int textY = row.y + (row.height - renderer.getLineHeight(UI_10_FONT_ID)) / 2;
  const int arrowX = row.x + row.width - 4 - renderer.getTextWidth(UI_12_FONT_ID, ">");
  renderer.drawText(UI_12_FONT_ID, arrowX, textY, ">");
  int reserved = row.x + row.width - arrowX;
  if (value) {
    const auto clipped = renderer.truncatedText(UI_10_FONT_ID, value, row.width / 2);
    const int width = renderer.getTextWidth(UI_10_FONT_ID, clipped.c_str());
    renderer.drawText(UI_10_FONT_ID, arrowX - 10 - width, textY, clipped.c_str());
    reserved += width + 10;
  }
  drawRowLabel(row, label, reserved);
  if (separator) renderer.fillRect(row.x, row.y + row.height - 1, row.width, 1, true);
  screen.frame().hit(row, action, actionValue, fui::InputTouch);
}

void FrontlightPanelActivity::drawStepRow(UiScreen& screen, const fui::Rect& row, const char* label, const char* value,
                                          const fui::ActionId action, const bool separator) {
  const int buttonY = row.y + (row.height - 44) / 2;
  const int plusX = row.x + row.width - STEPPER_BUTTON;
  const int minusX = plusX - STEPPER_VALUE - STEPPER_BUTTON;
  drawButton(screen, makeRect(minusX, buttonY, STEPPER_BUTTON, 44), "-", false, action, -1);
  drawButton(screen, makeRect(plusX, buttonY, STEPPER_BUTTON, 44), "+", false, action, 1);
  drawCentred(renderer, UI_10_FONT_ID, makeRect(minusX + STEPPER_BUTTON, row.y, STEPPER_VALUE, row.height), value,
              true);
  drawRowLabel(row, label, row.x + row.width - minusX);
  if (separator) renderer.fillRect(row.x, row.y + row.height - 1, row.width, 1, true);
}

void FrontlightPanelActivity::drawToggleRow(UiScreen& screen, const fui::Rect& row, const char* label, const bool on,
                                            const fui::ActionId action, const bool separator) {
  const int toggleX = row.x + row.width - TOGGLE_WIDTH - 4;
  const int toggleY = row.y + (row.height - TOGGLE_HEIGHT) / 2;
  if (GfxRenderer::isSketchStyle()) {
    // Kästchen mit Schieber: rechts ausgemalt ist an, links leer ist aus.
    renderer.drawRect(toggleX, toggleY, TOGGLE_WIDTH, TOGGLE_HEIGHT, 2, true);
    const int knobLeft = toggleX + (on ? TOGGLE_WIDTH - 27 : 5);
    if (on) {
      renderer.fillRect(knobLeft, toggleY + 5, 22, TOGGLE_HEIGHT - 10, true);
    } else {
      renderer.drawRect(knobLeft, toggleY + 5, 22, TOGGLE_HEIGHT - 10, true);
    }
  } else if (on) {
    renderer.fillRoundedRect(toggleX, toggleY, TOGGLE_WIDTH, TOGGLE_HEIGHT, 15, Color::Black);
    renderer.fillRoundedRect(toggleX + 29, toggleY + 3, 24, 24, 12, Color::White);
  } else {
    renderer.drawRoundedRect(toggleX, toggleY, TOGGLE_WIDTH, TOGGLE_HEIGHT, 2, 15, true);
    renderer.fillRoundedRect(toggleX + 4, toggleY + 4, 22, 22, 11, Color::Black);
  }
  drawRowLabel(row, label, TOGGLE_WIDTH + 8);
  if (separator) renderer.fillRect(row.x, row.y + row.height - 1, row.width, 1, true);
  screen.frame().hit(row, action, 0, fui::InputTouch);
}

void FrontlightPanelActivity::render(RenderLock&&) {
  panelBottom = sheetHeight();
  const int width = renderer.getScreenWidth();
  renderer.fillRect(0, 0, width, panelBottom, false);
  // Oberer Rand liegt außerhalb des Bildschirms, so bleiben nur die unteren Ecken rund.
  renderer.drawRoundedRect(0, -SHEET_RADIUS, width, panelBottom + SHEET_RADIUS, SHEET_BORDER, SHEET_RADIUS, true);
  renderer.fillRoundedRect(width / 2 - 30, panelBottom - 16, 60, 5, 2, Color::Black);
  renderUi();
  renderer.displayBuffer();
}
