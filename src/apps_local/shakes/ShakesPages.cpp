#include "ShakesPages.h"

#include <cstdio>
#include <cstring>

#include "../ui/LocalI18n.h"
#include "ShakesWriter.h"

// Die Nummern stammen aus getPlayerSave() des Servers.

namespace shakesui {
namespace {

using toybox::localize;

constexpr const char* kAttributes[5] = {"Strength", "Dexterity", "Intelligence", "Constitution", "Luck"};

const char* itemName(const int type) {
  static constexpr const char* kNames[] = {"Weapon", "Shield", "Chest armor", "Shoes", "Gloves",
                                           "Helmet", "Belt",   "Amulet",      "Ring",  "Talisman"};
  if (type < 1) return "";
  return localize(type <= 10 ? kNames[type - 1] : "Item");
}

// Die zwölf Werte eines Gegenstands ab `from`: Art, Bild, zwei Grundwerte,
// drei Attributarten, drei Attributwerte, Preise.
void itemValue(const shakes::Save& save, const int from, char* out, const size_t cap) {
  const int type = save.low(from);
  if (type == 0) {
    snprintf(out, cap, "%s", localize("empty"));
    return;
  }
  size_t n = 0;
  out[0] = '\0';
  const auto a = static_cast<long long>(save.at(from + 2));
  if (type == 1) {
    n = snprintf(out, cap, "%lld-%lld", a, static_cast<long long>(save.at(from + 3)));
  } else if (type == 2) {
    n = snprintf(out, cap, "%lld %%", a);
  } else if (type <= 7 && a > 0) {
    n = snprintf(out, cap, "%lld %s", a, localize("armor"));
  }
  long long bonus = 0;
  for (int i = 7; i <= 9; ++i) bonus += save.at(from + i);
  if (bonus > 0 && n < cap) snprintf(out + n, cap - n, "%s+%lld", n > 0 ? ", " : "", bonus);
}

void nowPage(Writer& w, const shakes::Save& s, const int64_t now) {
  const int status = static_cast<int>(s.at(45));
  const char* label = status == 2   ? localize("On a quest")
                      : status == 1 ? localize("City guard")
                                    : localize("Character");
  if (status == 0) {
    w.text(label, localize("free"));
  } else {
    w.timer(label, s.at(47), now, localize("done, collect it"));
  }
  w.heading(localize("Timers"));
  char minutes[24];
  snprintf(minutes, sizeof(minutes), "%lld min", static_cast<long long>(s.at(456) / 60));
  w.text(localize("Thirst for adventure"), minutes);
  w.timer(localize("Arena"), s.at(460), now, localize("ready"));
  w.timer(localize("Dungeon"), s.at(459), now, localize("ready"));
  if (s.at(572) > 0) w.timer(localize("Fortress build"), s.at(572), now, localize("done"));
  if (s.at(595) > 0) w.timer(localize("Gem search"), s.at(595), now, localize("done"));
  w.heading(localize("Supplies"));
  w.number(localize("Gold"), s.at(13) / 100);
  w.number(localize("Mushrooms"), s.at(14));
  w.number(localize("Hourglasses"), s.at(542));
  if (s.at(524) > 0) {
    w.number(localize("Wood"), s.at(544));
    w.number(localize("Stone"), s.at(545));
  }
}

void hero(Writer& w, const shakes::Snapshot& snapshot) {
  const shakes::Save& s = snapshot.save;
  char text[64];
  snprintf(text, sizeof(text), "%d", s.low(7));
  w.text(localize("Level"), text);
  w.text(localize("Race"), localize(shakes::raceName(s.low(27))));
  w.text(localize("Class"), localize(shakes::className(s.low(29))));
  w.of("XP", s.at(8), s.at(9));
  w.number(localize("Rank"), s.at(11));
  w.number(localize("Honor"), s.at(10));
  w.number(localize("Armor"), s.at(447));
  snprintf(text, sizeof(text), "%lld-%lld", static_cast<long long>(s.at(448)), static_cast<long long>(s.at(449)));
  w.text(localize("Damage"), text);
  if (s.at(438) >= 10000) w.number(localize("Scrapbook"), s.at(438) - 10000);
  w.heading(localize("Attributes"));
  for (int i = 0; i < 5; ++i) {
    char total[24], bonus[24];
    shakes::formatNumber(s.at(30 + i) + s.at(35 + i), total, sizeof(total));
    shakes::formatNumber(s.at(35 + i), bonus, sizeof(bonus));
    snprintf(text, sizeof(text), "%s (+%s)", total, bonus);
    w.text(localize(kAttributes[i]), text);
  }
}

void questRows(Writer& w, const shakes::Save& s, const int i) {
  char text[32];
  shakes::formatDuration(s.at(241 + i), text, sizeof(text));
  w.text(localize("Duration"), text);
  w.number("XP", s.at(280 + i));
  w.number(localize("Gold"), s.at(283 + i) / 100);
  const int item = s.low(244 + 12 * i);
  if (item > 0) w.text(localize("Loot"), itemName(item));
}

void tavern(Writer& w, const shakes::Save& s, const int64_t now) {
  char text[64];
  const int status = static_cast<int>(s.at(45));
  snprintf(text, sizeof(text), "%lld min", static_cast<long long>(s.at(456) / 60));
  w.text(localize("Thirst for adventure"), text);
  snprintf(text, sizeof(text), "%lld / 11", static_cast<long long>(s.at(457)));
  w.text(localize("Beers today"), text);
  if (status == 1) w.text(localize("City guard"), localize("no quests"));
  if (status == 2) {
    w.timer(localize("On a quest"), s.at(47), now, localize("done, collect it"));
    const int running = static_cast<int>(s.at(46));
    if (running >= 1 && running <= 3) questRows(w, s, running - 1);
  }
}

void gear(Writer& w, const shakes::Save& s) {
  // Ausrüstungsfächer in der Reihenfolge des Servers.
  static constexpr int kSlots[10] = {6, 3, 5, 4, 8, 7, 9, 10, 1, 2};
  char value[40];
  for (int i = 0; i < 10; ++i) {
    // Das letzte Fach (Schild) hat nur die Klasse Krieger.
    if (kSlots[i] == 2 && s.low(48 + 12 * i) == 0 && s.low(29) != 1) continue;
    itemValue(s, 48 + 12 * i, value, sizeof(value));
    w.text(itemName(kSlots[i]), value);
    if (s.low(48 + 12 * i) != 0) w.tap(i + 1);
  }
  w.heading(localize("Backpack"));
  int carried = 0;
  for (int i = 0; i < 5; ++i) {
    const int type = s.low(168 + 12 * i);
    if (type == 0) continue;
    ++carried;
    itemValue(s, 168 + 12 * i, value, sizeof(value));
    w.text(itemName(type), value);
    // Tränke und Edelsteine werden beim Anlegen verbraucht, die bleiben liegen.
    if (shakes::wornTap(type) != 0) w.tap(shakes::kWorn + 1 + i);
  }
  if (carried == 0) w.text(localize("Nothing in it"), "");
}

void fortress(Writer& w, const shakes::Save& s, const int64_t now) {
  if (s.at(524) <= 0) {
    w.text(localize("No fortress yet"), "");
    return;
  }
  w.of(localize("Wood"), s.at(544), s.at(568));
  w.of(localize("Stone"), s.at(545), s.at(569));
  w.number(localize("Wood per hour"), s.at(574));
  w.number(localize("Stone per hour"), s.at(575));
  if (s.at(572) > 0) w.timer(localize("Fortress build"), s.at(572), now, localize("done"));
  // Der Server tauscht für den Client Magier und Bogenschützen.
  w.heading(localize("Units"));
  w.number(localize("Soldiers"), s.low(547));
  w.number(localize("Archers"), s.high(547));
  w.number(localize("Mages"), s.low(548));
  w.heading(localize("Buildings"));
  static constexpr const char* kBuildings[12] = {"Fortress",   "Workers' quarters", "Woodcutter",    "Quarry",
                                                 "Gem mine",   "Academy",           "Archery guild", "Barracks",
                                                 "Mage tower", "Treasury",          "Smithy",        "Wall"};
  // Zwei Gebäude je Zeile, links und rechts, sonst passt die Seite nicht.
  for (int i = 0; i < 12; i += 2) {
    char left[40] = "", right[40] = "";
    if (s.at(524 + i) > 0) snprintf(left, sizeof(left), "%s %d", localize(kBuildings[i]), s.low(524 + i));
    if (s.at(525 + i) > 0) snprintf(right, sizeof(right), "%s %d", localize(kBuildings[i + 1]), s.low(525 + i));
    if (left[0] != '\0' || right[0] != '\0') w.text(left, right);
  }
}

void more(Writer& w, const shakes::Snapshot& snapshot, const int64_t now) {
  const shakes::Save& s = snapshot.save;
  char text[64];
  if (snapshot.guild[0] != '\0') w.text(localize("Guild"), snapshot.guild);
  static constexpr const char* kMounts[4] = {"Pig", "Horse", "Tiger", "Dragon"};
  const int mount = static_cast<int>(s.at(286));
  if (mount >= 1 && mount <= 4) {
    w.timer(localize(kMounts[mount - 1]), s.at(451), now, localize("expired"));
  } else {
    w.text(localize("Mount"), localize("none"));
  }
  w.number(localize("Lucky coins"), s.at(578));
  w.number(localize("Dice games left"), s.at(651));
  w.heading(localize("Potions"));
  int potions = 0;
  for (int i = 0; i < 3; ++i) {
    const int type = static_cast<int>(s.at(493 + i));
    if (type < 1 || shakes::secondsLeft(s.at(496 + i), now) == 0) continue;
    ++potions;
    snprintf(text, sizeof(text), "%s +%lld %%", localize(type >= 16 ? "Eternal life" : kAttributes[(type - 1) % 5]),
             static_cast<long long>(s.at(499 + i)));
    w.timer(text, s.at(496 + i), now, localize("expired"));
  }
  if (potions == 0) w.text(localize("No potion active"), "");
}

}  // namespace

const char* pageTitle(const Page page) {
  static constexpr const char* kTitles[kPages] = {"Now", "Hero", "Tavern", "Equipment", "Fortress", "More"};
  return localize(kTitles[static_cast<int>(page)]);
}

const char* pageTab(const Page page) {
  static constexpr const char* kTabs[kPages] = {"Now", "Hero", "Tavern", "Items", "Castle", "More"};
  return localize(kTabs[static_cast<int>(page)]);
}

const char* itemTitle(const int type) { return itemName(type); }

void buildQuest(const shakes::Save& save, const int quest, PageData& out) {
  out.count = 0;
  if (quest < 1 || quest > 3) return;
  Writer w{out};
  questRows(w, save, quest - 1);
  const int item = save.low(244 + 12 * (quest - 1));
  if (item > 0) {
    char value[40];
    itemValue(save, 244 + 12 * (quest - 1), value, sizeof(value));
    w.text(localize("Values"), value);
  }
  char text[32];
  const int64_t rest = save.at(456) - save.at(241 + quest - 1);
  snprintf(text, sizeof(text), "%lld min", static_cast<long long>(rest > 0 ? rest / 60 : 0));
  w.text(localize("Adventure lust after"), text);
}

namespace {

// Grundwerte und je eine Zeile pro Attribut.
void itemRows(Writer& w, const shakes::Save& s, const int from) {
  char text[48];
  const int type = s.low(from);
  const auto a = static_cast<long long>(s.at(from + 2));
  if (type == 1) {
    snprintf(text, sizeof(text), "%lld-%lld", a, static_cast<long long>(s.at(from + 3)));
    w.text(localize("Damage"), text);
  } else if (type == 2) {
    snprintf(text, sizeof(text), "%lld %%", a);
    w.text(localize("Block"), text);
  } else if (type <= 7 && a > 0) {
    w.number(localize("Armor"), a);
  }
  for (int i = 0; i < 3; ++i) {
    const int attribute = s.low(from + 4 + i);
    const int64_t bonus = s.at(from + 7 + i);
    if (bonus <= 0 || attribute < 1 || attribute > 6) continue;
    char number[32];
    shakes::formatNumber(bonus, number, sizeof(number));
    snprintf(text, sizeof(text), "+%s", number);
    w.text(localize(attribute == 6 ? "All attributes" : kAttributes[attribute - 1]), text);
  }
}

}  // namespace

void buildItem(const shakes::Save& save, const int tap, PageData& out) {
  out.count = 0;
  const int from = shakes::itemOffset(tap);
  if (from < 0 || save.low(from) == 0) return;
  Writer w{out};
  itemRows(w, save, from);
  if (tap <= shakes::kWorn) {
    if (shakes::freeCarried(save) < 0) w.text(localize("Backpack full, cannot take off."), "");
    return;
  }
  const int worn = shakes::wornTap(save.low(from));
  if (worn == 0) return;
  w.heading(localize("Worn now"));
  if (save.low(shakes::itemOffset(worn)) == 0) {
    w.text(localize("empty"), "");
  } else {
    itemRows(w, save, shakes::itemOffset(worn));
  }
  if (!shakes::classFits(save, from)) w.text(localize("Your class cannot wear this."), "");
}

void buildBeer(const shakes::Save& save, PageData& out) {
  out.count = 0;
  Writer w{out};
  w.text(localize("Cost"), localize("1 mushroom"));
  w.number(localize("Mushrooms"), save.at(14));
  char text[32];
  snprintf(text, sizeof(text), "%lld min", static_cast<long long>(save.at(456) / 60));
  w.text(localize("Thirst for adventure"), text);
  snprintf(text, sizeof(text), "%lld min", static_cast<long long>((save.at(456) + shakes::kBeerSeconds) / 60));
  w.text(localize("Adventure lust after"), text);
  snprintf(text, sizeof(text), "%lld / %d", static_cast<long long>(save.at(457)), shakes::kBeersPerDay);
  w.text(localize("Beers today"), text);
}

void buildPage(const shakes::Snapshot& snapshot, const Page page, const int64_t now, PageData& out) {
  out.count = 0;
  Writer w{out};
  switch (page) {
    case Page::Now:
      nowPage(w, snapshot.save, now);
      break;
    case Page::Hero:
      hero(w, snapshot);
      break;
    case Page::Tavern:
      tavern(w, snapshot.save, now);
      break;
    case Page::Gear:
      gear(w, snapshot.save);
      break;
    case Page::Fortress:
      fortress(w, snapshot.save, now);
      break;
    case Page::More:
      more(w, snapshot, now);
      break;
  }
}

}  // namespace shakesui
