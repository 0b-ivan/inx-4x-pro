#pragma once

// Hängt Zeilen an eine Seite an; was nicht mehr passt, fällt weg.

#include <cstdio>

#include "ShakesPages.h"

namespace shakesui {

// Hängt Zeilen an; was nicht mehr passt, fällt weg.
struct Writer {
  PageData& out;

  Line* next(const char* label, const bool heading) {
    if (out.count >= kMaxLines) return nullptr;
    Line& line = out.lines[out.count++];
    snprintf(line.label, sizeof(line.label), "%.39s", label);
    line.value[0] = '\0';
    line.heading = heading;
    line.tap = 0;
    return &line;
  }
  // Macht die zuletzt geschriebene Zeile antippbar.
  void tap(const int item) {
    if (out.count > 0) out.lines[out.count - 1].tap = static_cast<int8_t>(item);
  }
  void heading(const char* label) { next(label, true); }
  void text(const char* label, const char* value) {
    if (Line* line = next(label, false)) snprintf(line->value, sizeof(line->value), "%.39s", value);
  }
  void number(const char* label, const int64_t value) {
    char digits[32];
    shakes::formatNumber(value, digits, sizeof(digits));
    text(label, digits);
  }
  // of: "x von y"
  void of(const char* label, const int64_t value, const int64_t max) {
    char have[24], cap[24], both[52];
    shakes::formatNumber(value, have, sizeof(have));
    shakes::formatNumber(max, cap, sizeof(cap));
    snprintf(both, sizeof(both), "%s / %s", have, cap);
    text(label, both);
  }
  void timer(const char* label, const int64_t end, const int64_t now, const char* done) {
    const int64_t left = shakes::secondsLeft(end, now);
    if (left == 0) {
      text(label, done);
      return;
    }
    char duration[32];
    shakes::formatDuration(left, duration, sizeof(duration));
    text(label, duration);
  }
};

}  // namespace shakesui
