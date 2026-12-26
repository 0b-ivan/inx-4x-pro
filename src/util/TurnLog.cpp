#include "TurnLog.h"

#include <Arduino.h>
#include <HalGPIO.h>
#include <HalStorage.h>

#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <string>

namespace turnlog {
namespace {

constexpr char kPath[] = "/blaettern.log";
constexpr size_t kMaxBuffered = 8 * 1024;
constexpr size_t kMaxFile = 256 * 1024;
constexpr unsigned long kIdleMs = 2000;

// Lese- und Zeichen-Task schreiben beide.
std::mutex mutex;
std::string buffer;
unsigned long lastAdd = 0;
unsigned contacts = 0;
unsigned taps = 0;
unsigned swipes = 0;
unsigned turns = 0;
unsigned long lastDrawMs = 0;

}  // namespace

void add(const char* format, ...) {
  char line[160];
  const unsigned long now = millis();
  int used = snprintf(line, sizeof(line), "%lu ", now);
  va_list args;
  va_start(args, format);
  vsnprintf(line + used, sizeof(line) - used, format, args);
  va_end(args);
  const std::lock_guard<std::mutex> lock(mutex);
  lastAdd = now;
  if (buffer.size() < kMaxBuffered) {
    buffer += line;
    buffer += '\n';
  }
}

void pollInput(const HalGPIO& gpio) {
  float x = 0;
  float y = 0;
  float endX = 0;
  float endY = 0;
  if (gpio.wasTouchDown(x, y)) {
    contacts++;
    add("AUFLEGEN %.2f %.2f", x, y);
  }
  if (gpio.wasTouchReleased()) add("ABHEBEN nach %lu ms", gpio.lastTouchHeldMs());
  if (gpio.wasTouchTap(x, y)) {
    taps++;
    add("TIPP %.2f %.2f", x, y);
  }
  if (gpio.wasSwipe(x, y, endX, endY)) {
    swipes++;
    add("WISCH %.2f %.2f -> %.2f %.2f", x, y, endX, endY);
  }
  if (gpio.wasAnyReleased()) add("TASTE losgelassen");
}

void countTurn() { turns++; }

void drawn(const unsigned long ms) { lastDrawMs = ms; }

void summary(char* out, const size_t size) {
  snprintf(out, size, "Kontakt %u  Tipp %u  Wisch %u  Blatt %u  Bild %lu ms", contacts, taps, swipes, turns,
           lastDrawMs);
}

void flushWhenIdle() {
  std::string pending;
  {
    const std::lock_guard<std::mutex> lock(mutex);
    if (buffer.empty() || (millis() - lastAdd < kIdleMs && buffer.size() < kMaxBuffered / 2)) return;
    pending.swap(buffer);
  }
  {
    HalFile file;
    if (Storage.exists(kPath) && Storage.openFileForRead("DIAG", kPath, file) && file.size() > kMaxFile) {
      file.close();
      Storage.remove(kPath);
    }
  }
  HalFile file;
  if (Storage.openFileForAppend("DIAG", kPath, file)) file.write(pending.data(), pending.size());
}

}  // namespace turnlog
