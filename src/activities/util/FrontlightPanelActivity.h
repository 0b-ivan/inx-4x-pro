#pragma once

#include <string>
#include <vector>

#include "activities/Activity.h"
#include "components/UiAppHost.h"
#include "util/ButtonNavigator.h"

// Schnellmenü, das per Wisch von der Oberkante als Blatt aufgeht: Reiter Licht,
// Lesen (nur mit
// offenem Buch) und Gerät. Das Blatt ist in allen Reitern gleich hoch, weil der
// Bildschirm darunter während der Anzeige nicht neu gezeichnet wird.
class FrontlightPanelActivity final : public Activity, private UiAppHost {
  enum class Tab : uint8_t { Light, Book, Read, Device };

  // Einstellungen, bei deren Änderung ein offenes Buch neu umbrechen muss.
  struct ReaderLayout {
    uint8_t fontPointSize, fontFamily, orientation, lineSpacing, paragraphAlignment, screenMargin;
    uint8_t extraParagraphSpacing, hyphenation, embeddedStyle, focusReading, textAntiAliasing, imageRendering;
    std::string sdFontFamily;
    bool operator==(const ReaderLayout&) const = default;
  };
  static ReaderLayout currentLayout();

  ButtonNavigator buttonNavigator;
  Tab tab = Tab::Light;
  ReaderLayout layoutOnEnter{};
  std::vector<uint8_t> fontSizes;
  std::vector<std::string> dictionaries;

  uint8_t brightness = 60;
  uint8_t warmth = 50;
  bool lightOn = false;
  // lightOn spiegelt die Hardware und darf vom gespeicherten
  // SETTINGS.frontlightOn abweichen (Aufwachen ohne "Licht wiederherstellen").
  // Gespeichert wird es deshalb nur, wenn es hier angefasst wurde.
  bool lightOnChanged = false;
  bool settingsChanged = false;
  bool draggingSlider = false;
  bool bookOpen = false;
  bool hasBookNav = false;
  BookNavInfo nav{};
  int panelBottom = 0;

  static void panelScreen(UiScreen& screen, void* user);

  void onAction(const freeink::ui::ActionEvent& event);
  void buildPanelScreen(UiScreen& screen);
  void buildLightTab(UiScreen& screen, int x, int width, bool compact);
  void buildReadTab(UiScreen& screen, int x, int width, bool compact);
  void buildBookTab(UiScreen& screen, int x, int width, bool compact);
  void navigate(BookNav target);
  void buildDeviceTab(UiScreen& screen, int x, int width);

  void drawStatus(int x, int width) const;
  void drawButton(UiScreen& screen, const freeink::ui::Rect& rect, const char* label, bool filled,
                  freeink::ui::ActionId action, int16_t value);
  void drawSlider(UiScreen& screen, int x, int y, int width, const char* label, uint8_t percent,
                  freeink::ui::ActionId dragAction, freeink::ui::ActionId stepAction);
  void drawRowLabel(const freeink::ui::Rect& row, const char* label, int reserved) const;
  void drawValueRow(UiScreen& screen, const freeink::ui::Rect& row, const char* label, const char* value,
                    freeink::ui::ActionId action, bool separator, int16_t actionValue = 0);
  void drawStepRow(UiScreen& screen, const freeink::ui::Rect& row, const char* label, const char* value,
                   freeink::ui::ActionId action, bool separator);
  void drawToggleRow(UiScreen& screen, const freeink::ui::Rect& row, const char* label, bool on,
                     freeink::ui::ActionId action, bool separator);

  int sheetHeight() const;
  void setLight(bool on);
  void adjustBrightness(int delta);
  void adjustWarmth(int delta);
  void applyPreset(int index);
  void stepFontSize(int delta);
  void stepSleepTimeout(int delta);
  void cycleDictionary();
  const char* dictionaryLabel() const;
  void close();

 public:
  explicit FrontlightPanelActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool handleHomeGesture() override;
};
