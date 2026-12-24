#include "BootTrace.h"

#include <Arduino.h>
#include <BoardConfig.h>
#include <Preferences.h>
#include <driver/gpio.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include <soc/gpio_periph.h>
#include <soc/io_mux_reg.h>

#include <cstdio>
#include <cstring>

namespace boottrace {
namespace {

constexpr char NVS_NAMESPACE[] = "boot-trace";
constexpr char KEY_LOG[] = "log";
constexpr char KEY_SLEPT[] = "slept";
constexpr uint16_t NOT_SEEN = 0xFFFF;

struct Record {
  uint16_t seq;  // 0 = leer
  uint16_t releasedByMs;
  uint8_t resetReason;
  uint8_t wakeCause;
  uint8_t sleptBefore;
  uint8_t latchLevel;
  uint8_t pressedAtStart;
  uint8_t setupDone;
};

Record records[RECORDS] = {};
bool active = false;

void save() {
  Preferences prefs;
  if (!prefs.begin(NVS_NAMESPACE, false)) return;
  prefs.putBytes(KEY_LOG, records, sizeof(records));
  prefs.end();
}

bool buttonDown() { return digitalRead(BoardConfig::ACTIVE.input.power) == LOW; }

bool noteRelease() {
  if (records[0].releasedByMs != NOT_SEEN || buttonDown()) return false;
  const unsigned long now = millis();
  records[0].releasedByMs = now < NOT_SEEN ? static_cast<uint16_t>(now) : NOT_SEEN - 1;
  return true;
}

const char* resetName(uint8_t reason) {
  switch (reason) {
    case ESP_RST_POWERON:
      return "Kaltstart";
    case ESP_RST_DEEPSLEEP:
      return "Deep Sleep";
    case ESP_RST_SW:
      return "Neustart";
    case ESP_RST_PANIC:
      return "Absturz";
    case ESP_RST_BROWNOUT:
      return "Brownout";
    default:
      return "sonstiges";
  }
}

}  // namespace

void begin() {
  if (!BoardConfig::isX4Pro()) return;
  const int8_t latch = BoardConfig::ACTIVE.power.latch0;
  const int8_t power = BoardConfig::ACTIVE.input.power;
  if (latch < 0 || power < 0) return;

  // Nur den Eingangspuffer einschalten, Richtung und Hold bleiben unberührt.
  PIN_INPUT_ENABLE(GPIO_PIN_MUX_REG[latch]);
  const int latchLevel = gpio_get_level(static_cast<gpio_num_t>(latch));
  pinMode(power, INPUT_PULLUP);
  delayMicroseconds(50);
  const bool pressed = buttonDown();

  Preferences prefs;
  if (!prefs.begin(NVS_NAMESPACE, false)) return;
  if (prefs.getBytes(KEY_LOG, records, sizeof(records)) != sizeof(records)) memset(records, 0, sizeof(records));
  const bool slept = prefs.getBool(KEY_SLEPT, false);
  prefs.putBool(KEY_SLEPT, false);
  prefs.end();

  const uint16_t seq = records[0].seq + 1;
  memmove(&records[1], &records[0], sizeof(Record) * (RECORDS - 1));
  records[0] = {seq,
                NOT_SEEN,
                static_cast<uint8_t>(esp_reset_reason()),
                static_cast<uint8_t>(esp_sleep_get_wakeup_cause()),
                slept,
                static_cast<uint8_t>(latchLevel),
                pressed,
                0};
  active = true;
  noteRelease();
  save();
}

void poll() {
  if (active && noteRelease()) save();
}

void setupDone() {
  if (!active) return;
  noteRelease();
  records[0].setupDone = 1;
  save();
}

void markSleep() {
  Preferences prefs;
  if (!prefs.begin(NVS_NAMESPACE, false)) return;
  prefs.putBool(KEY_SLEPT, true);
  prefs.end();
}

bool format(int age, int line, char* out, size_t size) {
  if (age < 0 || age >= RECORDS || records[age].seq == 0) return false;
  const Record& r = records[age];
  if (line == 0) {
    snprintf(out, size, "#%u %s, Wake %u, vorher Schlaf %s", r.seq, resetName(r.resetReason), r.wakeCause,
             r.sleptBefore ? "ja" : "nein");
  } else {
    char release[16] = "-";
    if (r.releasedByMs != NOT_SEEN) snprintf(release, sizeof(release), "%ums", r.releasedByMs);
    snprintf(out, size, "  Latch %u, Taste %u, los %s, %s", r.latchLevel, r.pressedAtStart, release,
             r.setupDone ? "fertig" : "abgebrochen");
  }
  return true;
}

}  // namespace boottrace
