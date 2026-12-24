#include "DeviceInfoActivity.h"

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <WiFi.h>

#include "../Shelf.h"
#include "CrossPointSettings.h"
#ifndef SIMULATOR
#include <BootTrace.h>
#include <Esp.h>
#include <esp_system.h>
#include <esp_timer.h>
#endif

#include "../../components/UITheme.h"
#include "MappedInputManager.h"
#include "fontIds.h"

#ifndef CROSSPOINT_VERSION
#define CROSSPOINT_VERSION "unknown"
#endif

void DeviceInfoActivity::onEnter() {
  Activity::onEnter();
  scrollOffset = 0;
  requestUpdate();
}

void DeviceInfoActivity::onExit() { Activity::onExit(); }

void DeviceInfoActivity::loop() {
  buttonNavigator.onNext([this] {
    scrollOffset++;
    requestUpdate();
  });
  buttonNavigator.onPrevious([this] {
    if (scrollOffset > 0) scrollOffset--;
    requestUpdate();
  });

  if (mappedInput.wasPressed(MappedInputManager::Button::Back)) {
    shelf::leave(renderer, mappedInput);
    return;
  }

  {
    int tx_ = 0, ty_ = 0;
    if (mappedInput.wasScreenTapped(tx_, ty_)) {
      const int half = renderer.getScreenHeight() / 2;
      if (ty_ < half) {
        if (scrollOffset > 0) {
          scrollOffset--;
          requestUpdate();
        }
      } else {
        scrollOffset++;
        requestUpdate();
      }
    }
  }
}

void DeviceInfoActivity::render(RenderLock&&) {
  renderer.clearScreen();

  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto pageWidth = renderer.getScreenWidth();
  const auto pageHeight = renderer.getScreenHeight();

  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, "Device Info");

  const int lineH = renderer.getLineHeight(UI_10_FONT_ID) + 8;
  const int x = metrics.contentSidePadding;
  const int contentTop = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;
  const int contentBottom = pageHeight - metrics.buttonHintsHeight - metrics.verticalSpacing;
  const int visibleLines = (contentBottom - contentTop) / lineH;

  char lines[MAX_LINES][80];
  int n = 0;

  snprintf(lines[n++], 80, "Firmware:  %s", CROSSPOINT_VERSION);
  snprintf(
      lines[n++], 80, "Design:    %s",
      I18N.get(SETTINGS.uiTheme == CrossPointSettings::SKIZZE ? StrId::STR_THEME_SKIZZE : StrId::STR_THEME_TUSCHE));
#ifndef SIMULATOR
  // Die letzten Starts, neuester zuerst.
  for (int age = 0; age < boottrace::RECORDS; age++) {
    for (int line = 0; line < boottrace::LINES_PER_RECORD; line++) {
      if (boottrace::format(age, line, lines[n], 80)) n++;
    }
  }
#endif
#ifdef SIMULATOR
  // Explicitly virtual values: never pretend that host telemetry is ESP32 telemetry.
  snprintf(lines[n++], 80, "Chip:      simulated X4 Pro");
  snprintf(lines[n++], 80, "CPU:       virtual host");
  snprintf(lines[n++], 80, "Flash:     virtual card");
  snprintf(lines[n++], 80, "Free Heap: simulated");
#else
  snprintf(lines[n++], 80, "Chip:      %s  Rev %u", ESP.getChipModel(), (unsigned)ESP.getChipRevision());
  snprintf(lines[n++], 80, "CPU:       %u MHz", (unsigned)ESP.getCpuFreqMHz());
  snprintf(lines[n++], 80, "Flash:     %lu MB", (unsigned long)(ESP.getFlashChipSize() / (1024UL * 1024UL)));
  snprintf(lines[n++], 80, "Free Heap: %lu KB", (unsigned long)(esp_get_free_heap_size() / 1024));
#endif

  {
#ifdef SIMULATOR
    unsigned long uptimeSec = millis() / 1000UL;
#else
    int64_t uptimeUs = esp_timer_get_time();
    unsigned long uptimeSec = static_cast<unsigned long>(uptimeUs / 1000000LL);
#endif
    unsigned int h = uptimeSec / 3600;
    unsigned int m = (uptimeSec % 3600) / 60;
    unsigned int s = uptimeSec % 60;
    snprintf(lines[n++], 80, "Uptime:    %02u:%02u:%02u", h, m, s);
  }

  {
    if (WiFi.status() == WL_CONNECTED) {
      char ipBuf[20];
      snprintf(ipBuf, sizeof(ipBuf), "%s", WiFi.localIP().toString().c_str());
      snprintf(lines[n++], 80, "WiFi:      %s  %s", WiFi.SSID().c_str(), ipBuf);
    } else {
      snprintf(lines[n++], 80, "WiFi:      Off");
    }
  }

  snprintf(lines[n++], 80, "Screen:    800x480 e-ink");
  snprintf(lines[n++], 80, "Display:   SSD1677");

  int maxScroll = n - visibleLines;
  if (maxScroll < 0) maxScroll = 0;
  if (scrollOffset > maxScroll) scrollOffset = maxScroll;

  int y = contentTop;
  for (int i = scrollOffset; i < n && i < scrollOffset + visibleLines; i++) {
    renderer.drawText(UI_10_FONT_ID, x, y, lines[i]);
    y += lineH;
  }

  if (maxScroll > 0) {
    char scrollBuf[16];
    snprintf(scrollBuf, sizeof(scrollBuf), "%d/%d", scrollOffset + 1, maxScroll + 1);
    renderer.drawText(SMALL_FONT_ID, pageWidth - 60, contentTop, scrollBuf);
  }

  GUI.drawButtonHintsAlways(renderer, "Back", "", "Up", "Down");

  renderer.displayBuffer();
}
