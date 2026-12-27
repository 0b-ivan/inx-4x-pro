#include "ShakesFight.h"

#include <cstdio>
#include <cstring>

#include "../ui/LocalI18n.h"
#include "ShakesCore.h"
#include "ShakesWriter.h"

namespace shakes {

using toybox::localize;

int64_t fightId(const Stand& list, const int row) {
  if (row < 1 || row > kFightsShown) return 0;
  return list.root()["kaempfe"].at(row - 1)["id"].number();
}

int fightSteps(const Json& fight) {
  int steps = 0;
  const Json rounds = fight["runden"];
  for (int r = 0; rounds.at(r).exists(); ++r) {
    ++steps;
    const Json hits = rounds.at(r)["schlaege"];
    for (int h = 0; hits.at(h).exists(); ++h) ++steps;
  }
  return steps;
}

namespace {

constexpr const char* kClasses[9] = {"krieger",  "magier",    "kundschafter",   "assassine", "kampfmagier",
                                     "berserker", "daemonenjaeger", "druide",    "barde"};
constexpr const char* kMonsters[] = {"bestie",     "daemon",  "drache", "fledermaus", "geist",
                                     "schleim",    "skelett", "spinne", "troll"};

bool listed(const Json& ranges, const int monster) {
  for (int i = 0; ranges.at(i).exists(); ++i) {
    if (monster >= ranges.at(i).at(0).number() && monster <= ranges.at(i).at(1).number()) return true;
  }
  return false;
}

void addLine(Frame& frame, const char* text) {
  if (frame.lines == kLogLines) {
    memmove(frame.log[0], frame.log[1], sizeof(frame.log[0]) * (kLogLines - 1));
    --frame.lines;
  }
  snprintf(frame.log[frame.lines++], sizeof(frame.log[0]), "%s", text);
}

// Ein Schlag [Seite, Art, Leben danach]: Die Seite schlägt, das Leben gehört
// dem Gegner, außer bei der Wiederbelebung.
void applyHit(Frame& frame, const Json& hit, const int own) {
  const int side = (static_cast<int>(hit.at(0).number()) == own) ? 0 : 1;
  const int type = static_cast<int>(hit.at(1).number());
  const int64_t left = hit.at(2).number() > 0 ? hit.at(2).number() : 0;
  const char* who = frame.fighters[side].name;
  frame.fighters[0].hurt = false;
  frame.fighters[1].hurt = false;
  char text[80];
  if (type >= 200) {
    snprintf(text, sizeof(text), localize("%s sings"), who);
  } else if (type == 100) {
    frame.fighters[side].life = left;
    snprintf(text, sizeof(text), localize("%s rises again"), who);
  } else {
    Fighter& other = frame.fighters[1 - side];
    const int64_t damage = other.life > left ? other.life - left : 0;
    other.life = left;
    other.hurt = damage > 0;
    char amount[32];
    formatNumber(damage, amount, sizeof(amount));
    // 10, 11, 13, 14 sind dieselben Schläge mit der zweiten Waffe.
    const int plain = type >= 10 && type <= 14 ? type - 10 : type;
    if (plain == 3) {
      snprintf(text, sizeof(text), localize("%s: blocked"), who);
    } else if (plain == 4) {
      snprintf(text, sizeof(text), localize("%s: dodged"), who);
    } else {
      const char* format = plain == 1    ? "%s: %s critical"
                           : plain == 5  ? "%s: %s frenzy"
                           : plain == 15 ? "%s: %s fireball"
                           : plain == 20 ? "%s: %s extra strike"
                                         : "%s: %s damage";
      snprintf(text, sizeof(text), localize(format), who, amount);
    }
  }
  addLine(frame, text);
}

void startRound(Frame& frame, const Json& round, const int own) {
  for (int i = 0; i < 2; ++i) {
    const Json from = round["kaempfer"].at(i == 0 ? own : 1 - own);
    Fighter& to = frame.fighters[i];
    from["name"].text(to.name, sizeof(to.name));
    to.level = from["stufe"].number();
    to.life = from["leben"].number();
    to.lifeMax = from["leben_max"].number();
    to.klasse = static_cast<int>(from["klasse"].number());
    to.monster = static_cast<int>(from["monster"].number());
    to.player = from["volk"].exists();
    to.hurt = false;
  }
}

}  // namespace

void fightFrame(const Json& fight, const int step, Frame& out) {
  out = {};
  const Json rounds = fight["runden"];
  while (rounds.at(out.rounds).exists()) ++out.rounds;
  out.won = fight["gewonnen"].truth();
  const int own = fight["ich"].number() == 1 ? 1 : 0;
  // In den Schlägen steht die Seite als 0 oder 1, wie in `kaempfer`.
  int at = 0;
  for (int r = 0; r < out.rounds && at <= step; ++r) {
    const Json round = rounds.at(r);
    startRound(out, round, own);
    out.round = r + 1;
    ++at;
    const Json hits = round["schlaege"];
    for (int h = 0; hits.at(h).exists() && at <= step; ++h, ++at) applyHit(out, hits.at(h), own);
  }
  out.done = step >= fightSteps(fight) - 1;
}

const char* figureFor(const Fighter& who, const Json& table) {
  const bool byClass = who.player || who.monster == 0 || (who.monster >= 391 && who.monster <= 399);
  if (byClass) {
    const int klasse = !who.player && who.monster > 0 ? who.monster - 390 : who.klasse;
    return klasse >= 1 && klasse <= 9 ? kClasses[klasse - 1] : "unbekannt";
  }
  const Json ranges = table["monster_bereiche"];
  for (const char* figure : kClasses) {
    if (listed(ranges[figure], who.monster)) return figure;
  }
  for (const char* figure : kMonsters) {
    if (listed(ranges[figure], who.monster)) return figure;
  }
  return "unbekannt";
}

bool facesLeft(const char* figure) {
  for (const char* klass : kClasses) {
    if (strcmp(figure, klass) == 0) return false;
  }
  return true;
}

bool buildFightsUrl(const char* server, const int64_t id, char* out, const size_t cap) {
  if (!buildDeviceUrl(server, out, cap)) return false;
  const size_t length = strlen(out);
  const int written = id > 0 ? snprintf(out + length, cap - length, "?bereich=kampf&id=%lld", static_cast<long long>(id))
                             : snprintf(out + length, cap - length, "?bereich=kaempfe");
  return written > 0 && static_cast<size_t>(written) < cap - length;
}

}  // namespace shakes

namespace shakesui {

using shakes::Json;
using toybox::localize;

const char* fightKind(const Json& fight) {
  struct Kind {
    const char* key;
    const char* label;
  };
  static constexpr Kind kKinds[] = {{"arena", "Arena"},
                                    {"auftrag", "Quest"},
                                    {"dungeon", "Dungeon"},
                                    {"turm", "Tower"},
                                    {"schattenwelt", "Shadow world"},
                                    {"daemonenportal", "Demon portal"},
                                    {"gildenportal", "Guild portal"},
                                    {"haustier_dungeon", "Pet dungeon"},
                                    {"haustier_arena", "Pet arena"},
                                    {"hydra", "Hydra"},
                                    {"unterwelt", "Underworld"},
                                    {"festung_angriff", "Fortress attack"},
                                    {"festung_abwehr", "Fortress defense"},
                                    {"hellevator", "Hellevator"}};
  char art[24];
  fight["art"].text(art, sizeof(art));
  for (const Kind& kind : kKinds) {
    if (strcmp(art, kind.key) == 0) return localize(kind.label);
  }
  return localize("Fight");
}

namespace {

// Kürzt an einer UTF-8-Grenze, damit rechts Platz für das Ergebnis bleibt.
void clip(char* text, size_t max) {
  if (strlen(text) <= max) return;
  while (max > 0 && (static_cast<unsigned char>(text[max]) & 0xC0) == 0x80) --max;
  snprintf(text + max, 4, "...");
}

}  // namespace

void buildFightList(const shakes::Stand& list, PageData& out) {
  out.count = 0;
  Writer w{out};
  const Json fights = list.root()["kaempfe"];
  for (int i = 0; i < shakes::kFightsShown && fights.at(i).exists(); ++i) {
    const Json fight = fights.at(i);
    char name[24], label[40];
    fight["gegner"].text(name, sizeof(name));
    snprintf(label, sizeof(label), "%s: %s", fightKind(fight), name);
    clip(label, 22);
    w.text(label, localize(fight["gewonnen"].truth() ? "won" : "lost"));
    w.tap(i + 1);
  }
  if (out.count == 0) w.text(localize("No fights saved yet."), "");
}

void buildLoot(const Json& fight, PageData& out) {
  out.count = 0;
  Writer w{out};
  struct Loot {
    const char* key;
    const char* label;
  };
  static constexpr Loot kLoot[] = {{"ep", "XP"},       {"gold", "Gold"},  {"ehre", "Honor"},
                                   {"seelen", "Souls"}, {"holz", "Wood"}, {"stein", "Stone"}};
  const Json loot = fight["beute"];
  for (const Loot& entry : kLoot) {
    const int64_t value = loot[entry.key].number();
    if (value != 0) w.number(localize(entry.label), value);
  }
  char item[40];
  loot["item"].text(item, sizeof(item));
  if (item[0] != '\0') w.text(item, "");
}

}  // namespace shakesui
