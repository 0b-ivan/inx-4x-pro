#include <algorithm>
#include <cstdio>
#include <cstring>

#include "RandweltCore.h"
#include "RandweltPages.h"

using namespace randwelt;

namespace {
int failures = 0;
#define CHECK(condition)                                          \
  do {                                                            \
    if (!(condition)) {                                           \
      ++failures;                                                 \
      printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #condition); \
    }                                                             \
  } while (0)

State hero(const uint32_t seed, const int race = kMensch, const int cls = kSetzer) {
  uint8_t points[kAttrCount] = {};
  points[classInfo(cls).main] = 3;
  points[kZaeh] += 1;
  State state{};
  createHero(state, seed, race, cls, "Alva", points);
  return state;
}

void creation() {
  State state = hero(1, kFalzling, kGlossator);
  CHECK(valid(state));
  CHECK(state.attr[kGeschick] == 7);
  CHECK(state.attr[kZaeh] == 5);
  CHECK(state.attr[kWissen] == 8);
  CHECK(state.bagCount == 1);
  CHECK(effective(state, kWissen) == 8);
  CHECK(strcmp(itemName(state.bag[0].name), "Lesebändchen") == 0);
  CHECK(strcmp(itemName(state.equipped[kWaffe].name), "Rotstiftstummel") == 0);

  uint8_t none[kAttrCount] = {};
  createHero(state, 0, kMensch, kSetzer, "Ääääääääääääääääääää", none);
  CHECK(valid(state));
  CHECK(strlen(state.name) == 24);
}

void quests() {
  State state = hero(7);
  rollOffers(state);
  CHECK(state.offer[0] != state.offer[1] && state.offer[1] != state.offer[2] && state.offer[0] != state.offer[2]);
  accept(state, 1);
  CHECK(state.hasQuest && state.quest.need == 20);
  readPages(state, 19);
  CHECK(state.hasQuest && !state.hasReport);
  readPages(state, 6);
  CHECK(!state.hasQuest && state.hasReport);
  CHECK(state.ink == 5);
  const uint32_t gold = state.report.gold;
  CHECK(gold >= 18 && gold <= 40);
  accept(state, 0);
  CHECK(!state.hasQuest);  // erst den Bericht lesen
  collect(state);
  CHECK(state.gold == gold && !state.hasReport);
  CHECK(state.level == 2);  // 22 Erfahrung beim Menschen

  // Der Vorrat fließt in den nächsten Auftrag.
  accept(state, 0);
  CHECK(state.hasQuest && state.quest.have == 5 && state.ink == 0);

  readPages(state, 1000);
  CHECK(state.ink == kInkMax);
}

void bag() {
  State state = hero(3);
  const int before = attack(state);
  equip(state, 0);
  CHECK(state.bagCount == 0);  // „Nichts“ wandert nicht in die Tasche
  CHECK(attack(state) == before + 1);
  CHECK(effective(state, kWissen) == 7);

  state.bag[0] = Item{5, kWaffe, 9, {}};
  state.bagCount = 1;
  equip(state, 0);
  CHECK(state.bagCount == 1 && state.equipped[kWaffe].value == 9 && state.bag[0].value == 2);
  sell(state, 0);
  CHECK(state.bagCount == 0 && state.gold == 6);
  sell(state, 0);
  CHECK(state.gold == 6);

  state.hasReport = 1;
  state.report = Report{};
  state.report.hasItem = 1;
  state.report.item = Item{5, kWaffe, 4, {}};
  state.bagCount = kBagSize;
  const Report report = collect(state);
  CHECK(report.sold == 12 && state.gold == 18 && state.bagCount == kBagSize);
}

void training() {
  State state = hero(3);
  CHECK(!train(state, kKraft));
  state.gold = 100;
  CHECK(train(state, kKraft));
  CHECK(state.gold == 88 && trainCost(state, kKraft) == 18);
}

void fights() {
  State state = hero(11);
  state.attr[kKraft] = 200;
  const Fight won = fight(state);
  CHECK(won.won && won.rounds >= 1 && state.floor == 1 && state.gold == won.gold);

  // Keller geschafft: der Dachboden schließt direkt an.
  state = hero(11);
  state.floor = kEnemiesPerDungeon;
  CHECK(valid(state) && canFight(state));

  state = hero(11, kLeimling);
  state.floor = 9;
  const Fight lost = fight(state);
  CHECK(!lost.won && state.floor == 9 && state.rest == 8);
  CHECK(!canFight(state));
  CHECK(fight(state).rounds == 0);
  readPages(state, 8);
  CHECK(canFight(state));

  state = hero(5, kMensch, kKartograf);
  state.floor = 4;
  const Fight first = fight(state);
  CHECK(first.round[0].unseen && first.round[0].taken == 0);

  // Gleicher Saatwert, gleicher Kampf.
  State a = hero(99);
  State b = hero(99);
  const Fight fa = fight(a);
  const Fight fb = fight(b);
  CHECK(fa.rounds == fb.rounds && fa.round[0].dealt == fb.round[0].dealt && a.seed == b.seed);
}

void attic() {
  for (int floor = kEnemiesPerDungeon; floor < kEnemyCount; ++floor) {
    State state = hero(17, kMensch, kSetzer);
    state.floor = static_cast<uint8_t>(floor);
    state.attr[kZaeh] = 200;
    state.equipped[kRuestung].value = 30;
    const Enemy& foe = enemy(floor);
    const Fight result = fight(state);
    int healed = 0;
    int asleep = 0;
    int slipped = 0;
    for (int i = 0; i < result.rounds; ++i) {
      const Round& round = result.round[i];
      healed += round.healed;
      asleep += round.asleep;
      slipped += round.slipped;
      CHECK((!round.asleep && !round.slipped) || round.dealt == 0);
      // Durchdringende Gegner treffen trotz Rüstung mit fast vollem Schaden.
      if (round.taken > 0 && foe.trait == kPiercing) CHECK(round.taken >= foe.damage * 8 / 10);
      CHECK(round.enemyHp <= foe.hp);
    }
    CHECK((foe.trait == kHealing) == (healed > 0));
    CHECK((foe.trait == kDrowsy) == (asleep > 0));
    CHECK(foe.trait == kSlippery || slipped == 0);
  }

  // Die neuen Namen liegen hinter den alten.
  CHECK(strcmp(itemName(25), "Erstausgabe-Splitter") == 0);
  CHECK(strcmp(itemName(26), "Goldprägestempel") == 0);
  CHECK(strcmp(itemName(34), "Stern aus dem Dachfenster") == 0);
}

int median(int (&values)[51]) {
  std::sort(values, values + 51);
  return values[25];
}

// Jede Kombination muss beide Dungeons in einer vernünftigen Zahl Seiten schaffen.
void balance() {
  for (int race = 0; race < kRaceCount; ++race) {
    for (int cls = 0; cls < kClassCount; ++cls) {
      int results[51];
      int cellars[51];
      for (int run = 0; run < 51; ++run) {
        State state = hero(static_cast<uint32_t>(run + 1) * 7919u, race, cls);
        int cellar = 0;
        while (state.floor < kEnemyCount && state.pages < 3000) {
          if (!state.hasQuest && !state.hasReport) accept(state, 1);
          readPages(state, 1);
          if (state.hasReport) collect(state);
          for (int i = state.bagCount - 1; i >= 0; --i) {
            if (i < state.bagCount && state.bag[i].value > state.equipped[state.bag[i].slot].value) equip(state, i);
          }
          while (state.bagCount) sell(state, 0);
          const int order[4] = {classInfo(cls).main, kZaeh, classInfo(cls).main, kGeschick};
          for (;;) {
            int best = order[0];
            for (const int k : order) {
              if (trainCost(state, k) < trainCost(state, best)) best = k;
            }
            if (!train(state, best)) break;
          }
          if (canFight(state)) {
            int wins = 0;
            for (int i = 0; i < 10; ++i) {
              State trial = state;
              trial.seed = (trial.seed + i * 13u) % 2147483646u + 1;
              wins += fight(trial).won;
            }
            if (wins >= 4) fight(state);
          }
          if (cellar == 0 && state.floor >= kEnemiesPerDungeon) cellar = static_cast<int>(state.pages);
        }
        results[run] = static_cast<int>(state.pages);
        cellars[run] = cellar ? cellar : 3000;
      }
      const int total = median(results);
      const int first = median(cellars);
      printf("  %s %s: Keller nach %d, Dachboden nach %d Seiten (Median)\n", raceInfo(race).name, classInfo(cls).name,
             first, total);
      CHECK(first >= 120 && first <= 450);
      CHECK(total >= first + 250 && total <= 900);
    }
  }
}

void pages() {
  PageCounter counter;
  counter.open(1000);
  counter.turn(true, 1000 + kMinPageMs - 1);
  CHECK(counter.count() == 0);
  counter.turn(true, 1000 + 3 * kMinPageMs);
  CHECK(counter.count() == 1);
  counter.turn(false, 1000 + 5 * kMinPageMs);
  CHECK(counter.count() == 1);
  CHECK(counter.take() == 1 && counter.count() == 0);
}
}  // namespace

int main() {
  creation();
  quests();
  bag();
  training();
  fights();
  attic();
  balance();
  pages();
  printf("%s\n", failures ? "FEHLGESCHLAGEN" : "OK");
  return failures ? 1 : 0;
}
