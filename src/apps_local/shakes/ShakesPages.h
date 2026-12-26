#pragma once

// Macht aus einem Spielstand die Zeilen der einzelnen Seiten. Keine Hardware.

#include "ShakesCore.h"

namespace shakesui {

enum class Page : uint8_t { Now, Hero, Tavern, Gear, Fortress, More };
constexpr int kPages = 6;

constexpr int kMaxLines = 24;

struct Line {
  char label[40];
  char value[40];
  bool heading;
};

struct PageData {
  Line lines[kMaxLines];
  int count = 0;
};

const char* pageTitle(Page page);
// Kurzform für die Reiterleiste.
const char* pageTab(Page page);

// now: geschätzte Serverzeit, gegen die die Restzeiten laufen.
void buildPage(const shakes::Snapshot& snapshot, Page page, int64_t now, PageData& out);

}  // namespace shakesui
