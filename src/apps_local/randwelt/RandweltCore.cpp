#include "RandweltCore.h"

#include <cstring>

namespace randwelt {
namespace {

constexpr RaceInfo kRaces[kRaceCount] = {
    {"Falzling", "Aus gefaltetem Papier. Wendig und dünn.", "weicht öfter aus", {0, 2, 0, -1}},
    {"Tintling", "Aus einem Klecks entstanden. Belesen, weich.", "15 % mehr Münzen", {-1, 0, 2, 0}},
    {"Leimling", "Vom Buchbinder übrig. Zäh und klebrig.", "nur 8 Seiten Erholung", {0, -1, 0, 2}},
    {"Mensch", "Ist beim Lesen hineingefallen.", "10 % mehr Erfahrung", {0, 0, 0, 0}},
};

constexpr ClassInfo kClasses[kClassCount] = {
    {"Setzer", "Haut mit Bleilettern zu.", "Bleisatz: jede 3. Runde Wuchtschlag", kKraft},
    {"Kartograf", "Trifft, bevor man ihn findet.", "Vorsprung: 2 Runden ohne Gegenschlag", kGeschick},
    {"Glossator", "Widerlegt Gegner am Seitenrand.", "Randnotiz: ignoriert Rüstung", kWissen},
};

constexpr Enemy kEnemies[kEnemyCount] = {
    {"Staubmilbe", 75, 14, 0, kPlain},
    {"Silbenfresser", 91, 17, 1, kPlain},
    {"Druckfehlerteufel", 104, 20, 2, kPlain},
    {"Lesezeichendieb", 117, 22, 3, kPlain},
    {"Schimmelgraf", 127, 24, 4, kPlain},
    {"Fußnotenschwarm", 130, 25, 5, kPlain},
    {"Zensor", 156, 29, 7, kPlain},
    {"Spoilergeist", 182, 34, 8, kPlain},
    {"Der Rotstift", 214, 39, 10, kPlain},
    {"Bücherwurm, der Alte", 286, 46, 12, kPlain},
    // Dachboden
    {"Silberfischchen", 275, 45, 9, kSlippery},
    {"Stapelgolem", 295, 47, 26, kPlain},
    {"Die Kleidermotte", 315, 48, 11, kPiercing},
    {"Zwillingsnachdruck", 370, 56, 12, kDouble},
    {"Stockfleck", 365, 52, 12, kHealing},
    {"Die Leseflaute", 415, 58, 13, kDrowsy},
    {"Der Raubdruck", 455, 65, 14, kDouble},
    {"Der Klappentexter", 430, 60, 15, kSlippery},
    {"Antiquariatsgespenst", 445, 60, 16, kPiercing},
    {"Die letzte Seite", 485, 58, 18, kHealing},
};

constexpr DungeonInfo kDungeons[kDungeonCount] = {
    {"Der Keller", "der verlorenen Seiten", "Der Alte ist besiegt. Über dir knarrt eine Luke."},
    {"Der Dachboden", "der ungelesenen Bücher", "Die letzte Seite ist umgeblättert. Hier oben ist jetzt Ruhe."},
};

constexpr QuestText kQuests[kQuestCount] = {
    {"Die verschwundene Fußnote", "Ein Gelehrter vermisst Fußnote 7. Er weint ein bisschen.",
     "Du findest sie unter einem Kaffeefleck. Sie behauptet, sie sei jetzt eine Endnote."},
    {"Komma entlaufen", "Ohne es will den Satz „Wir essen, Opa“ niemand mehr lesen.",
     "Du fängst das Komma mit dem Netz. Opa atmet auf."},
    {"Staub auf Seite 300", "So weit liest hier sonst keiner. Sieh nach dem Rechten.",
     "Unter dem Staub liegt ein Beutel Münzen und ein beleidigtes Ende."},
    {"Eselsohr geradebiegen", "Jemand hat eine Seite geknickt. Die Bewohner rutschen ab.",
     "Du biegst die Ecke zurück. Drei Dorfbewohner klettern wieder hoch."},
    {"Silbe zu verschenken", "Eine Trennstrich-Bande raubt Wortenden.",
     "Die Bande ergibt sich. „Urinstinkt“ wird wieder richtig getrennt."},
    {"Der Klappentext lügt", "Er verspricht einen Drachen. Prüfe das.",
     "Es ist eine Eidechse mit guter Werbeabteilung."},
    {"Nachts im Register", "Unter Z klappert etwas.",
     "Ein Zwerg sortiert sich selbst falsch ein. Du hilfst ihm nach Z."},
    {"Tintenklecks breitet sich aus", "Er hat schon zwei Absätze verschluckt.",
     "Du wischst ihn auf. Einer der Absätze war nicht gut, aber nun ja."},
};

// Die ersten sieben Stufen je Platz liegen am Stück, die drei vom Dachboden
// dahinter, damit gespeicherte Namen ihre Nummer behalten.
constexpr int kTiers = 7;
constexpr int kAtticTiers = 3;
constexpr uint8_t kNameNothing = 0;
constexpr uint8_t kNameClassWeapon = 1;  // +Klasse
constexpr uint8_t kNameNewspaperHat = 4;
constexpr uint8_t kNameLoot = 5;  // +Slot*kTiers+Stufe

constexpr uint8_t kNameAttic = kNameLoot + kSlotCount * kTiers;  // +Slot*kAtticTiers+Stufe

constexpr uint8_t kNameSeal = kNameAttic + kSlotCount * kAtticTiers;

constexpr const char* kItemNames[kNameSeal + 1] = {
    "Nichts",
    "Bleiletter",
    "Zirkel",
    "Rotstiftstummel",
    "Zeitungshut",
    "Federkiel",
    "Brieföffner",
    "Lineal aus Eiche",
    "Stahlfeder",
    "Falzbein",
    "Siegelstempel",
    "Buchbinderahle",
    "Papphemd",
    "Leinenrücken",
    "Lederband",
    "Schutzumschlag",
    "Halbledereinband",
    "Eisenschließe",
    "Prachteinband",
    "Glückspfennig",
    "Trockenblume",
    "Lesebändchen",
    "Alte Fahrkarte",
    "Kastanie",
    "Messinglupe",
    "Erstausgabe-Splitter",
    "Goldprägestempel",
    "Kupferstichel",
    "Vergessene Feder",
    "Pergamentpanzer",
    "Metallschnitt",
    "Unzerreißbarer Einband",
    "Signierte Widmung",
    "Verbotenes Exlibris",
    "Stern aus dem Dachfenster",
    "Buchsiegel",
};

constexpr int kNeed[kOfferCount] = {10, 20, 40};
constexpr int kLootChance[kOfferCount] = {20, 45, 100};

// Park-Miller. Der Saatwert bleibt immer in [1, 2^31-2].
uint32_t next(State& state) {
  state.seed = static_cast<uint32_t>((static_cast<uint64_t>(state.seed) * 16807u) % 2147483647u);
  return state.seed;
}

uint32_t below(State& state, const uint32_t bound) { return next(state) % bound; }

bool chance(State& state, const int permille) { return static_cast<int>(below(state, 1000)) < permille; }

uint32_t rounded(const uint64_t value, const uint64_t divisor) {
  return static_cast<uint32_t>((value + divisor / 2) / divisor);
}

void addXp(State& state, const int xp, uint8_t& levelUp) {
  int total = state.xp + xp;
  while (total >= xpNeeded(state)) {
    total -= xpNeeded(state);
    ++state.level;
    levelUp = 1;
  }
  state.xp = static_cast<uint16_t>(total);
}

void addInk(State& state, const uint32_t pages) {
  const uint32_t total = state.ink + pages;
  state.ink = static_cast<uint8_t>(total > kInkMax ? kInkMax : total);
}

Item rollItem(State& state, const bool longQuest) {
  Item item{};
  item.slot = static_cast<uint8_t>(below(state, kSlotCount));
  // Stufe = (Level-1)/2 + Zufall 0..1,5, bei langen Aufträgen +0,5; in Zehnteln.
  int tier = ((state.level - 1) * 5 + static_cast<int>(below(state, 15)) + (longQuest ? 5 : 0)) / 10;
  const int top = state.floor >= kEnemiesPerDungeon ? kTiers + kAtticTiers - 1 : kTiers - 1;
  if (tier > top) tier = top;
  const bool charm = item.slot == kTalisman;
  item.value = static_cast<uint8_t>((charm ? 1 : 3) + tier * (charm ? 1 : 2) + static_cast<int>(below(state, 3)));
  item.name = static_cast<uint8_t>(tier < kTiers ? kNameLoot + item.slot * kTiers + tier
                                                 : kNameAttic + item.slot * kAtticTiers + tier - kTiers);
  if (below(state, 2) == 0) {
    const int up = static_cast<int>(below(state, kAttrCount));
    const int down = (up + 1 + static_cast<int>(below(state, kAttrCount - 1))) % kAttrCount;
    const int amount = 1 + static_cast<int>(below(state, 3));
    item.mod[up] = static_cast<int8_t>(amount);
    if (amount > 1) item.mod[down] = -1;
  }
  return item;
}

void finishQuest(State& state) {
  const Quest quest = state.quest;
  int offer = 0;
  while (offer < kOfferCount - 1 && kNeed[offer] != quest.need) ++offer;

  Report report{};
  report.id = quest.id;
  const uint64_t perPage = 100 + 8 * state.level + 2 * effective(state, kWissen);
  const uint64_t luck = 90 + below(state, 41);
  const uint64_t perk = state.race == kTintling ? 115 : 100;
  report.gold = static_cast<uint16_t>(rounded(quest.need * perPage * luck * perk, 1000000));
  report.xp = static_cast<uint16_t>(rounded(quest.need * (state.race == kMensch ? 110 : 100), 100));
  if (static_cast<int>(below(state, 100)) < kLootChance[offer]) {
    report.hasItem = 1;
    report.item = rollItem(state, offer == kOfferCount - 1);
  }

  state.report = report;
  state.hasReport = 1;
  state.hasQuest = 0;
}

void advance(State& state, const uint32_t pages) {
  if (!state.hasQuest) return;
  const uint32_t have = state.quest.have + pages;
  if (have < state.quest.need) {
    state.quest.have = static_cast<uint16_t>(have);
    return;
  }
  finishQuest(state);
  addInk(state, have - state.quest.need);
}

}  // namespace

const RaceInfo& raceInfo(const int race) { return kRaces[race >= 0 && race < kRaceCount ? race : 0]; }
const ClassInfo& classInfo(const int cls) { return kClasses[cls >= 0 && cls < kClassCount ? cls : 0]; }
const Enemy& enemy(const int index) { return kEnemies[index >= 0 && index < kEnemyCount ? index : 0]; }
const DungeonInfo& dungeonInfo(const int dungeon) {
  return kDungeons[dungeon >= 0 && dungeon < kDungeonCount ? dungeon : 0];
}
const char* traitText(const int trait) {
  constexpr const char* texts[kTraitCount] = {"sehr dicke Rüstung",        "weicht jedem vierten Schlag aus",
                                              "frisst sich durch Rüstung", "schlägt zweimal zu",
                                              "heilt sich jede Runde",     "jede 4. Runde nickst du ein"};
  return texts[trait >= 0 && trait < kTraitCount ? trait : 0];
}
const QuestText& questText(const int id) { return kQuests[id >= 0 && id < kQuestCount ? id : 0]; }

const char* itemName(const int index) {
  constexpr int count = sizeof(kItemNames) / sizeof(kItemNames[0]);
  return kItemNames[index >= 0 && index < count ? index : 0];
}

const char* attrName(const int attr) {
  constexpr const char* names[kAttrCount] = {"Kraft", "Geschick", "Wissen", "Zähigkeit"};
  return names[attr >= 0 && attr < kAttrCount ? attr : 0];
}

const char* slotName(const int slot) {
  constexpr const char* names[kSlotCount] = {"Waffe", "Rüstung", "Talisman"};
  return names[slot >= 0 && slot < kSlotCount ? slot : 0];
}

int freePoints(const int race) { return race == kMensch ? 6 : 4; }

void createHero(State& state, const uint32_t seed, const int race, const int cls, const char* name,
                const uint8_t points[kAttrCount]) {
  state = State{};
  state.seed = seed % 2147483646u + 1;
  state.race = static_cast<uint8_t>(race);
  state.cls = static_cast<uint8_t>(cls);
  strncpy(state.name, name, kNameBytes - 1);
  // Ein abgeschnittenes UTF-8-Zeichen am Ende entfernen.
  size_t len = strlen(state.name);
  size_t lead = len;
  while (lead > 0 && (static_cast<unsigned char>(state.name[lead - 1]) & 0xC0) == 0x80) --lead;
  if (lead > 0 && static_cast<unsigned char>(state.name[lead - 1]) >= 0xC0) {
    const auto first = static_cast<unsigned char>(state.name[lead - 1]);
    const size_t need = first >= 0xF0 ? 4 : first >= 0xE0 ? 3 : 2;
    if (len - (lead - 1) < need) state.name[lead - 1] = '\0';
  }
  state.level = 1;
  for (int i = 0; i < kAttrCount; ++i) {
    state.attr[i] = static_cast<uint16_t>(5 + kRaces[race].mod[i] + points[i]);
  }
  state.equipped[kWaffe] = Item{static_cast<uint8_t>(kNameClassWeapon + cls), kWaffe, 2, {}};
  state.equipped[kRuestung] = Item{kNameNewspaperHat, kRuestung, 1, {}};
  state.equipped[kTalisman] = Item{kNameNothing, kTalisman, 0, {}};
  // Lesebändchen, +2 Wissen.
  state.bag[0] = Item{kNameLoot + kTalisman * kTiers + 2, kTalisman, 1, {0, 0, 2, 0}};
  state.bagCount = 1;
}

int effective(const State& state, const int attr) {
  int value = state.attr[attr];
  for (const Item& item : state.equipped) value += item.mod[attr];
  return value > 0 ? value : 0;
}

int attack(const State& state) {
  return state.equipped[kWaffe].value + effective(state, classInfo(state.cls).main) + state.equipped[kTalisman].value;
}

int armor(const State& state) {
  const int strength = (effective(state, kKraft) - 5) / 3;
  return state.equipped[kRuestung].value + state.equipped[kTalisman].value / 2 + (strength > 0 ? strength : 0);
}

int maxHp(const State& state) { return 40 + 8 * effective(state, kZaeh) + 6 * state.level; }

int xpNeeded(const State& state) { return 20 + 15 * (state.level - 1); }

uint32_t trainCost(const State& state, const int attr) { return 12u + 6u * state.trained[attr]; }

uint32_t price(const Item& item) {
  uint32_t total = item.value * 3u;
  for (const int8_t mod : item.mod) {
    if (mod > 0) total += mod * 4u;
  }
  return total;
}

int questNeed(const int offer) { return kNeed[offer >= 0 && offer < kOfferCount ? offer : 0]; }

void rollOffers(State& state) {
  if (state.hasOffers) return;
  int count = 0;
  while (count < kOfferCount) {
    const auto id = static_cast<uint8_t>(below(state, kQuestCount));
    bool fresh = true;
    for (int i = 0; i < count; ++i) fresh = fresh && state.offer[i] != id;
    if (fresh) state.offer[count++] = id;
  }
  state.hasOffers = 1;
}

void accept(State& state, const int offer) {
  if (state.hasQuest || state.hasReport || offer < 0 || offer >= kOfferCount) return;
  rollOffers(state);
  state.quest = Quest{state.offer[offer], static_cast<uint8_t>(kNeed[offer]), 0};
  state.hasQuest = 1;
  state.hasOffers = 0;
  const uint32_t used = state.ink < kNeed[offer] ? state.ink : kNeed[offer];
  state.ink = static_cast<uint8_t>(state.ink - used);
  advance(state, used);
}

void readPages(State& state, const uint32_t pages) {
  if (pages == 0) return;
  state.pages += pages;
  state.rest = static_cast<uint8_t>(state.rest > pages ? state.rest - pages : 0);
  if (state.hasQuest) {
    advance(state, pages);
  } else {
    addInk(state, pages);
  }
}

Report collect(State& state) {
  if (!state.hasReport) return Report{};
  Report report = state.report;
  state.hasReport = 0;
  state.gold += report.gold;
  addXp(state, report.xp, report.levelUp);
  if (report.hasItem) {
    if (state.bagCount < kBagSize) {
      state.bag[state.bagCount++] = report.item;
    } else {
      const uint32_t value = price(report.item);
      report.sold = static_cast<uint8_t>(value > 255 ? 255 : value);
      state.gold += value;
    }
  }
  return report;
}

bool train(State& state, const int attr) {
  if (attr < 0 || attr >= kAttrCount) return false;
  const uint32_t cost = trainCost(state, attr);
  if (state.gold < cost) return false;
  state.gold -= cost;
  ++state.attr[attr];
  ++state.trained[attr];
  return true;
}

void equip(State& state, const int bagIndex) {
  if (bagIndex < 0 || bagIndex >= state.bagCount) return;
  const Item item = state.bag[bagIndex];
  const Item old = state.equipped[item.slot];
  state.equipped[item.slot] = item;
  if (old.value > 0) {
    state.bag[bagIndex] = old;
    return;
  }
  for (int i = bagIndex; i + 1 < state.bagCount; ++i) state.bag[i] = state.bag[i + 1];
  --state.bagCount;
}

void sell(State& state, const int bagIndex) {
  if (bagIndex < 0 || bagIndex >= state.bagCount) return;
  state.gold += price(state.bag[bagIndex]);
  for (int i = bagIndex; i + 1 < state.bagCount; ++i) state.bag[i] = state.bag[i + 1];
  --state.bagCount;
}

bool canFight(const State& state) { return state.floor < kEnemyCount && state.rest == 0; }

namespace {

// Spielt die Runden aus und setzt won. Beute und Folgen regelt der Aufrufer.
void duel(State& state, const Enemy& foe, Fight& result) {
  int hero = maxHp(state);
  int other = foe.hp;
  result.heroMax = static_cast<uint16_t>(hero);
  result.enemyMax = foe.hp;

  const int dexterity = effective(state, kGeschick);
  const int critPermille = dexterity * 15 < 400 ? dexterity * 15 : 400;
  const int dodge = dexterity * 12 + (state.race == kFalzling ? 80 : 0);
  const int dodgePermille = dodge < 450 ? dodge : 450;

  for (int number = 1; number <= kMaxRounds && hero > 0 && other > 0; ++number) {
    Round& round = result.round[result.rounds++];
    round.crit = chance(state, critPermille);
    round.heavy = state.cls == kSetzer && number % 3 == 0;
    uint64_t dealt = static_cast<uint64_t>(attack(state)) * (800 + below(state, 401));
    dealt *= round.crit ? 18 : 10;
    dealt *= round.heavy ? 19 : 10;
    int damage = static_cast<int>(rounded(dealt, 100000)) - (state.cls == kGlossator ? 0 : foe.armor);
    if (damage < 1) damage = 1;
    round.asleep = foe.trait == kDrowsy && number % 4 == 0;
    round.slipped = !round.asleep && foe.trait == kSlippery && chance(state, 250);
    if (round.asleep || round.slipped) {
      damage = 0;
      round.crit = false;
      round.heavy = false;
    }
    round.dealt = static_cast<uint16_t>(damage);
    other -= damage;

    if (other > 0) {
      if (state.cls == kKartograf && number <= 2) {
        round.unseen = true;
      } else if (chance(state, dodgePermille)) {
        round.dodged = true;
      } else {
        const int guard = foe.trait == kPiercing ? 0 : armor(state);
        const int blows = foe.trait == kDouble ? 2 : 1;
        const int percent = foe.trait == kDouble ? 65 : 100;
        int taken = 0;
        for (int blow = 0; blow < blows; ++blow) {
          const uint64_t raw = static_cast<uint64_t>(foe.damage) * (800 + below(state, 401)) * percent;
          const int back = static_cast<int>(rounded(raw, 100000)) - guard;
          taken += back < 1 ? 1 : back;
        }
        round.taken = static_cast<uint16_t>(taken);
        hero -= taken;
      }
      if (foe.trait == kHealing) {
        const int heal = static_cast<int>(rounded(foe.hp * 4u, 100));
        const int missing = foe.hp - other;
        round.healed = static_cast<uint16_t>(heal < missing ? heal : missing);
        other += round.healed;
      }
    }
    round.heroHp = static_cast<uint16_t>(hero > 0 ? hero : 0);
    round.enemyHp = static_cast<uint16_t>(other > 0 ? other : 0);
  }

  result.won = other <= 0 ? 1 : 0;
  if (!result.won) state.rest = state.race == kLeimling ? 8 : 15;
}

int lootTier(const State& state) {
  const int top = state.floor >= kEnemiesPerDungeon ? kTiers + kAtticTiers - 1 : kTiers - 1;
  const int tier = (state.level - 1) / 2;
  return tier > top ? top : tier;
}

}  // namespace

Fight fight(State& state) {
  Fight result{};
  result.enemy = state.floor;
  if (!canFight(state)) return result;
  duel(state, kEnemies[state.floor], result);
  if (result.won) {
    result.gold = static_cast<uint16_t>(20 + state.floor * 10);
    state.gold += result.gold;
    ++state.floor;
  }
  return result;
}

Enemy wardenEnemy(const State& state) {
  const Enemy& base = enemy(state.floor < kEnemyCount ? state.floor : kEnemyCount - 1);
  return Enemy{"", static_cast<uint16_t>(rounded(base.hp * 75u, 100)),
               static_cast<uint16_t>(rounded(base.damage * 80u, 100)), base.armor, kPlain};
}

Fight fightWarden(State& state, const int chapter) {
  Fight result{};
  result.chapter = static_cast<uint16_t>(chapter);
  if (state.rest != 0 || chapter <= 0) return result;
  duel(state, wardenEnemy(state), result);
  if (!result.won) return result;

  result.gold = 10;
  const int slot = chapter % kSlotCount;
  const int tier = lootTier(state);
  const bool charm = slot == kTalisman;
  Item item{};
  item.slot = static_cast<uint8_t>(slot);
  item.value = static_cast<uint8_t>((charm ? 1 : 3) + tier * (charm ? 1 : 2));
  item.name = static_cast<uint8_t>(tier < kTiers ? kNameLoot + slot * kTiers + tier
                                                 : kNameAttic + slot * kAtticTiers + tier - kTiers);
  item.mod[chapter % kAttrCount] = 1;
  if (state.bagCount < kBagSize) {
    state.bag[state.bagCount++] = item;
    result.loot = item.name;
  } else {
    result.gold = static_cast<uint16_t>(result.gold + price(item));
  }
  state.gold += result.gold;
  return result;
}

bool giveSeal(State& state) {
  if (state.bagCount >= kBagSize) return false;
  state.bag[state.bagCount++] = Item{kNameSeal, kTalisman, 4, {0, 0, 3, 2}};
  return true;
}

bool valid(const State& state) {
  if (state.seed == 0 || state.seed >= 2147483647u) return false;
  if (state.race >= kRaceCount || state.cls >= kClassCount) return false;
  if (state.level == 0 || state.bagCount > kBagSize || state.floor > kEnemyCount) return false;
  if (memchr(state.name, '\0', kNameBytes) == nullptr) return false;
  for (int i = 0; i < kSlotCount; ++i) {
    if (state.equipped[i].slot != i) return false;
  }
  for (int i = 0; i < state.bagCount; ++i) {
    if (state.bag[i].slot >= kSlotCount) return false;
  }
  if (state.hasReport && state.report.hasItem && state.report.item.slot >= kSlotCount) return false;
  if (state.hasQuest && (state.quest.id >= kQuestCount || state.quest.have >= state.quest.need)) return false;
  return true;
}

}  // namespace randwelt
