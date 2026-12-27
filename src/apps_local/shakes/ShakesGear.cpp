#include "ShakesGear.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "../ui/LocalI18n.h"
#include "ShakesWriter.h"

namespace shakes {
namespace {

// Arten in der Reihenfolge der getragenen Plätze.
constexpr const char* kArts[kWorn] = {"helm", "brust",    "handschuhe", "stiefel", "kette",
                                      "guertel", "ring", "talisman",   "waffe",   "schild"};

Json entry(const Json& list, const int place) {
  const Json items = list["items"];
  for (int i = 0; items.at(i).exists(); ++i) {
    if (items.at(i)["platz"].number() == place) return items.at(i);
  }
  return {};
}

}  // namespace

bool usableGear(const Stand& gear) {
  if (gear.length == 0 || gear.length >= kStandCap) return false;
  const Json all = gear.root();
  return all.isObject() && all["ausruestung"]["items"].exists() && all["rucksack"]["items"].exists();
}

Json gearItem(const Stand& gear, const int tap) {
  if (tap >= 1 && tap <= kWorn) return entry(gear.root()["ausruestung"], tap);
  if (tap > kWorn && tap <= kWorn + kCarried) return entry(gear.root()["rucksack"], tap - kWorn);
  return {};
}

int wornSlot(const Json& item) {
  char art[16];
  item["art"].text(art, sizeof(art));
  for (int i = 0; i < kWorn; ++i) {
    if (strcmp(art, kArts[i]) == 0) return i + 1;
  }
  return 0;
}

bool backpackFree(const Stand& gear) {
  for (int i = 1; i <= kCarried; ++i) {
    if (!gearItem(gear, kWorn + i).exists()) return true;
  }
  return false;
}

bool mayEquip(const Stand& gear) { return gear.root()["darf_ausruesten"].truth(); }

bool planMove(const Stand& gear, const int tap, Move& out) {
  const Json item = gearItem(gear, tap);
  if (!item.exists() || !mayEquip(gear)) return false;
  out = {};
  out.item = item["id"].number();
  out.wear = tap > kWorn;
  if (out.item <= 0) return false;
  if (!out.wear) return backpackFree(gear);
  out.target = wornSlot(item);
  if (out.target == 0 || !item["tragbar"].truth()) return false;
  out.expected = gearItem(gear, out.target)["id"].number();
  return true;
}

bool buildMoveBody(const Move& move, char* out, const size_t cap) {
  const int written =
      snprintf(out, cap, "item=%lld&ziel=%s&dort=%lld", static_cast<long long>(move.item),
               move.wear ? "ausruestung" : "rucksack", static_cast<long long>(move.expected));
  return written > 0 && static_cast<size_t>(written) < cap;
}

bool moveArrived(const Stand& gear, const Move& move) {
  const int first = move.wear ? 1 : kWorn + 1;
  const int last = move.wear ? kWorn : kWorn + kCarried;
  for (int tap = first; tap <= last; ++tap) {
    if (gearItem(gear, tap)["id"].number() == move.item) return true;
  }
  return false;
}

bool buildGearUrl(const char* server, const bool move, char* out, const size_t cap) {
  if (!buildDeviceUrl(server, out, cap)) return false;
  const size_t length = strlen(out);
  const int written = snprintf(out + length, cap - length, "%s", move ? "?aktion=ausruesten" : "?bereich=ausruestung");
  return written > 0 && static_cast<size_t>(written) < cap - length;
}

}  // namespace shakes

namespace shakesui {
namespace {

using shakes::Json;
using toybox::localize;

// Überschriften der getragenen Plätze.
constexpr const char* kSlotNames[shakes::kWorn] = {"Helmet", "Chest armor", "Gloves", "Shoes",  "Amulet",
                                                   "Belt",   "Ring",        "Talisman", "Weapon", "Shield"};

const char* slotName(const int slot) { return slot >= 1 && slot <= shakes::kWorn ? localize(kSlotNames[slot - 1]) : localize("Item"); }

struct Attribute {
  const char* key;
  const char* label;
};
constexpr Attribute kValues[] = {{"staerke", "Strength"},
                                 {"geschick", "Dexterity"},
                                 {"intelligenz", "Intelligence"},
                                 {"ausdauer", "Constitution"},
                                 {"glueck", "Luck"}};

// Grundwert und Summe der Attribute in einer Zeile.
void summary(const Json& item, char* out, const size_t cap) {
  if (!item.exists()) {
    snprintf(out, cap, "%s", localize("empty"));
    return;
  }
  size_t n = 0;
  out[0] = '\0';
  if (item["schaden"].exists()) {
    n = snprintf(out, cap, "%lld-%lld", static_cast<long long>(item["schaden"].at(0).number()),
                 static_cast<long long>(item["schaden"].at(1).number()));
  } else if (item["blocken"].exists()) {
    n = snprintf(out, cap, "%lld %%", static_cast<long long>(item["blocken"].number()));
  } else if (item["ruestung"].number() > 0) {
    n = snprintf(out, cap, "%lld %s", static_cast<long long>(item["ruestung"].number()), localize("armor"));
  }
  long long bonus = 0;
  for (const Attribute& a : kValues) bonus += item["werte"][a.key].number();
  if (bonus > 0 && n < cap) snprintf(out + n, cap - n, "%s+%lld", n > 0 ? ", " : "", bonus);
}

void itemRows(Writer& w, const Json& item) {
  char text[40];
  item["name"].text(text, sizeof(text));
  w.text(text, "");
  if (item["schaden"].exists()) {
    snprintf(text, sizeof(text), "%lld-%lld", static_cast<long long>(item["schaden"].at(0).number()),
             static_cast<long long>(item["schaden"].at(1).number()));
    w.text(localize("Damage"), text);
  } else if (item["blocken"].exists()) {
    snprintf(text, sizeof(text), "%lld %%", static_cast<long long>(item["blocken"].number()));
    w.text(localize("Block"), text);
  } else if (item["ruestung"].number() > 0) {
    w.number(localize("Armor"), item["ruestung"].number());
  }
  for (const Attribute& a : kValues) {
    const int64_t value = item["werte"][a.key].number();
    if (value == 0) continue;
    char digits[32];
    shakes::formatNumber(value, digits, sizeof(digits));
    snprintf(text, sizeof(text), "%s%s", value > 0 ? "+" : "", digits);
    w.text(localize(a.label), text);
  }
  // Rune, Edelstein und Verzauberung schreibt der Server fertig aus.
  for (const char* key : {"rune", "edelstein", "zauber"}) {
    item[key].text(text, sizeof(text));
    if (text[0] != '\0') w.text(text, "");
  }
}

}  // namespace

const char* moveError(const int status, const char* error) {
  const auto is = [error](const char* what) { return strcmp(error, what) == 0; };
  if (status == 403 && is("nicht_erlaubt")) return "Equipping is off for this reader. Allow it in the game.";
  if (status == 403 && is("gesperrt")) return "The character is locked.";
  if (status == 409) return "Something changed in the game. Look again.";
  if (status == 422 && is("klasse")) return "Your class cannot wear this.";
  if (status == 422 && is("voll")) return "Backpack full, cannot take off.";
  if (status == 422) return "This item cannot go there.";
  if (status == 503 && is("beschaeftigt")) return "The game is busy. Try again.";
  if (status == 503) return "The game is under maintenance.";
  if (status == 400 || status == 405) return "The server cannot do this yet.";
  return nullptr;
}

void buildGearPage(const shakes::Stand& gear, PageData& out) {
  out.count = 0;
  Writer w{out};
  char value[40];
  for (int slot = 1; slot <= shakes::kWorn; ++slot) {
    const Json item = shakes::gearItem(gear, slot);
    // Den Schild hat nur der Krieger, die zweite Waffe nur der Assassine.
    if (slot == shakes::kWorn && !item.exists()) continue;
    summary(item, value, sizeof(value));
    w.text(slotName(slot), value);
    if (item.exists()) w.tap(slot);
  }
  w.heading(localize("Backpack"));
  bool any = false;
  for (int i = 1; i <= shakes::kCarried; ++i) {
    const Json item = shakes::gearItem(gear, shakes::kWorn + i);
    if (!item.exists()) continue;
    any = true;
    const int slot = shakes::wornSlot(item);
    if (slot == 0) {
      // Tränke, Schlüssel und Edelsteine kann der Reader nicht anlegen.
      item["name"].text(value, sizeof(value));
      w.text(value, "");
      continue;
    }
    summary(item, value, sizeof(value));
    w.text(slotName(slot), value);
    w.tap(shakes::kWorn + i);
  }
  if (!any) w.text(localize("empty"), "");
}

void buildGearItem(const shakes::Stand& gear, const int tap, PageData& out) {
  out.count = 0;
  const Json item = shakes::gearItem(gear, tap);
  if (!item.exists()) return;
  Writer w{out};
  itemRows(w, item);
  if (!shakes::mayEquip(gear)) w.text(localize("Equipping is off for this reader."), "");
  if (tap <= shakes::kWorn) {
    if (!shakes::backpackFree(gear)) w.text(localize("Backpack full, cannot take off."), "");
    return;
  }
  const int slot = shakes::wornSlot(item);
  if (slot == 0) return;
  if (!item["tragbar"].truth()) w.text(localize("Your class cannot wear this."), "");
  w.heading(localize("Worn now"));
  const Json worn = shakes::gearItem(gear, slot);
  if (!worn.exists()) {
    w.text(localize("empty"), "");
  } else {
    itemRows(w, worn);
  }
}

const char* gearTitle(const shakes::Stand& gear, const int tap) {
  return slotName(tap <= shakes::kWorn ? tap : shakes::wornSlot(shakes::gearItem(gear, tap)));
}

}  // namespace shakesui
