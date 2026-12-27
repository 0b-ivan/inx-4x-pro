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
  int8_t tap;  // antippbarer Gegenstand, 0 keiner
};

struct PageData {
  Line lines[kMaxLines];
  int count = 0;
};

const char* pageTitle(Page page);
const char* itemTitle(int type);
// Kurzform für die Reiterleiste.
const char* pageTab(Page page);

// Angebot eines der drei Aufträge (1 bis 3) als Zeilen, ohne Überschrift.
void buildQuest(const shakes::Save& save, int quest, PageData& out);

// Was ein Bier kostet und bringt.
void buildBeer(const shakes::Save& save, PageData& out);

// Ein Gegenstand mit seinen Werten, bei einem aus dem Rucksack dazu das
// getragene Teil derselben Art.
void buildItem(const shakes::Save& save, int tap, PageData& out);

// now: geschätzte Serverzeit, gegen die die Restzeiten laufen.
void buildPage(const shakes::Snapshot& snapshot, Page page, int64_t now, PageData& out);

}  // namespace shakesui
