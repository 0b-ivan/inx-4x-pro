#pragma once

#include <cstddef>
#include <cstdint>

// Messprotokoll der letzten Starts des X4 Pro im NVS, lesbar unter Device Info.
// Ein Start wird eingetragen, sobald setup() läuft, also auch wenn er danach
// abbricht. Was vor setup() ausfällt, hinterlässt keinen Eintrag.
namespace boottrace {

constexpr int RECORDS = 4;
constexpr int LINES_PER_RECORD = 2;

// Als Erstes in setup(), noch vor holdPowerRails(): liest Latch und Taste.
void begin();

// Zwischenstand sichern: hält fest, ab wann die Taste losgelassen war.
void poll();

// setup() ist vollständig durchgelaufen.
void setupDone();

// Unmittelbar vor esp_deep_sleep_start().
void markSleep();

// Schreibt Zeile `line` (0 oder 1) des Eintrags `age` (0 = dieser Start).
// false, wenn es den Eintrag nicht gibt.
bool format(int age, int line, char* out, size_t size);

}  // namespace boottrace
