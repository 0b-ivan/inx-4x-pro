#pragma once

// Regeln des Rollenspiels „Randwelt“. Freistehendes C++17 ohne Gerät, ohne
// Heap und ohne Uhr: der Zufall kommt allein aus State::seed, damit jeder
// Kampf in host-tests/randwelt nachstellbar ist.

#include <cstddef>
#include <cstdint>

namespace randwelt {

enum Attr : uint8_t { kKraft, kGeschick, kWissen, kZaeh, kAttrCount };
enum Slot : uint8_t { kWaffe, kRuestung, kTalisman, kSlotCount };
enum Race : uint8_t { kFalzling, kTintling, kLeimling, kMensch, kRaceCount };
enum Class : uint8_t { kSetzer, kKartograf, kGlossator, kClassCount };

constexpr int kBagSize = 10;
constexpr int kInkMax = 60;
constexpr int kEnemiesPerDungeon = 10;
constexpr int kDungeonCount = 2;
constexpr int kEnemyCount = kEnemiesPerDungeon * kDungeonCount;
constexpr int kQuestCount = 8;
constexpr int kOfferCount = 3;
constexpr int kMaxRounds = 20;
constexpr int kNameBytes = 25;  // inklusive Nullbyte

struct Item {
  uint8_t name;  // Index für itemName()
  uint8_t slot;
  uint8_t value;
  int8_t mod[kAttrCount];
};

struct Quest {
  uint8_t id;
  uint8_t need;
  uint16_t have;
};

struct Report {
  uint8_t id;
  uint8_t hasItem;
  uint8_t sold;  // Münzen, wenn die Tasche voll war
  uint8_t levelUp;
  uint16_t xp;
  uint16_t gold;
  Item item;
};

struct State {
  uint32_t seed;
  uint8_t race;
  uint8_t cls;
  char name[kNameBytes];
  uint16_t level;
  uint16_t xp;
  uint32_t gold;
  uint16_t attr[kAttrCount];
  uint16_t trained[kAttrCount];
  Item equipped[kSlotCount];
  Item bag[kBagSize];
  uint8_t bagCount;
  uint8_t ink;
  uint8_t hasQuest;
  Quest quest;
  uint8_t hasReport;
  Report report;
  uint8_t floor;  // besiegte Gegner
  uint8_t rest;   // Seiten bis zum nächsten Kampf
  uint32_t pages;
  uint8_t hasOffers;
  uint8_t offer[kOfferCount];
};

// Eigenart eines Gegners auf dem Dachboden.
enum Trait : uint8_t { kPlain, kSlippery, kPiercing, kDouble, kHealing, kDrowsy, kTraitCount };

struct Enemy {
  const char* name;
  uint16_t hp;
  uint16_t damage;
  uint16_t armor;
  Trait trait;
};

struct DungeonInfo {
  const char* name;
  const char* about;
  const char* cleared;
};

struct Round {
  uint16_t dealt;
  uint16_t taken;
  uint16_t heroHp;
  uint16_t enemyHp;
  bool crit;
  bool heavy;
  bool dodged;
  bool unseen;
  bool asleep;      // Leseflaute: Held setzt aus
  bool slipped;     // Gegner ist weggehuscht
  uint16_t healed;  // am Rundenende, in enemyHp enthalten
};

struct Fight {
  uint8_t enemy;
  uint8_t won;
  uint8_t rounds;
  uint16_t heroMax;
  uint16_t enemyMax;
  uint16_t gold;
  uint16_t chapter;  // >0: Kapitelhüter
  uint8_t loot;      // Name der Beute, 0 = keine
  Round round[kMaxRounds];
};

struct QuestText {
  const char* title;
  const char* task;
  const char* result;
};

struct RaceInfo {
  const char* name;
  const char* about;
  const char* perk;
  int8_t mod[kAttrCount];
};

struct ClassInfo {
  const char* name;
  const char* about;
  const char* perk;
  Attr main;
};

const RaceInfo& raceInfo(int race);
const ClassInfo& classInfo(int cls);
const Enemy& enemy(int index);
const DungeonInfo& dungeonInfo(int dungeon);
// Kurzbeschreibung der Eigenart; kPlain nennt die dicke Rüstung.
const char* traitText(int trait);
const QuestText& questText(int id);
const char* itemName(int index);
const char* attrName(int attr);
const char* slotName(int slot);

int freePoints(int race);
void createHero(State& state, uint32_t seed, int race, int cls, const char* name, const uint8_t points[kAttrCount]);

int effective(const State& state, int attr);
int attack(const State& state);
int armor(const State& state);
int maxHp(const State& state);
int xpNeeded(const State& state);
uint32_t trainCost(const State& state, int attr);
uint32_t price(const Item& item);
int questNeed(int offer);

void rollOffers(State& state);
void accept(State& state, int offer);
void readPages(State& state, uint32_t pages);
// Schließt den Bericht ab und schreibt Münzen, Erfahrung und Beute gut.
Report collect(State& state);
bool train(State& state, int attr);
void equip(State& state, int bagIndex);
void sell(State& state, int bagIndex);
bool canFight(const State& state);
Fight fight(State& state);
// Der Hüter eines gelesenen Kapitels: schwächer als der nächste Gegner, mit
// sicherer Beute. Erholung gilt wie im Keller.
Fight fightWarden(State& state, int chapter);
Enemy wardenEnemy(const State& state);
// Legt das Siegel eines ausgelesenen Buchs in die Tasche. false, wenn voll.
bool giveSeal(State& state);

// Prüft, ob ein geladener Stand in sich stimmig ist.
bool valid(const State& state);

}  // namespace randwelt
