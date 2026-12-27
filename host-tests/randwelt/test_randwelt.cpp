#include <algorithm>
#include <cstdio>
#include <cstring>

#include "RandweltBook.h"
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

void warden() {
  State state = hero(11);
  state.attr[kKraft] = 200;
  const Fight won = fightWarden(state, 4);
  CHECK(won.won && won.chapter == 4 && won.gold == 10 && state.gold == 10 && state.floor == 0);
  CHECK(won.loot != 0 && state.bagCount == 2 && state.bag[1].slot == 4 % kSlotCount);
  CHECK(wardenEnemy(state).hp == 56);
  CHECK(valid(state));

  state = hero(11);
  state.floor = kEnemyCount;
  state.attr[kKraft] = 2000;
  CHECK(fightWarden(state, 1).won);  // auch nach dem letzten Gegner

  state = hero(3);
  CHECK(giveSeal(state));
  CHECK(strcmp(itemName(state.bag[1].name), "Buchsiegel") == 0);
  state.bagCount = kBagSize;
  CHECK(!giveSeal(state));
}

void book() {
  BookState b{};
  openBook(b, bookHash("/books/alice.epub"));
  CHECK(!chapterSeen(b, 1, true));  // erste Seite: nur merken
  for (int i = 0; i < kPagesPerWarden - 1; ++i) pageCounted(b);
  CHECK(chapterSeen(b, 2, true) && b.wardenChapter == 0);  // zu kurz gelesen
  pageCounted(b);
  CHECK(chapterSeen(b, 3, true) && b.wardenChapter == 3);
  CHECK(!chapterSeen(b, 2, true) && !chapterSeen(b, 3, true));  // zurück und wieder vor
  CHECK(!chapterSeen(b, -1, true));

  // Münzen: alle paar Seiten eine, sie bleibt auf ihrer Seite.
  b = BookState{};
  openBook(b, 7);
  int due = 0;
  for (int i = 0; i < 60; ++i) {
    pageCounted(b);
    if (b.coinDue) {
      ++due;
      CHECK(b.coinDue >= 1 && b.coinDue <= 3);
      CHECK(placeCoin(b, 2, static_cast<uint32_t>(i) * 100));
    }
  }
  CHECK(due >= 8 && due <= 12);
  b = BookState{};
  openBook(b, 7);
  b.coinDue = 2;
  CHECK(placeCoin(b, 1, 500));
  CHECK(coinAt(b, 1, 500) == 2 && coinAt(b, 1, 501) == 0);
  openBook(b, 8);
  CHECK(coinAt(b, 1, 500) == 0);  // anderes Buch
  openBook(b, 7);
  CHECK(takeCoin(b, 1, 500) == 2 && b.looseCoins == 2 && takeCoin(b, 1, 500) == 0);
  // Ist alles belegt, verfällt die älteste.
  for (int i = 0; i <= kMaxCoins; ++i) {
    b.coinDue = 1;
    CHECK(placeCoin(b, 3, static_cast<uint32_t>(i)));
  }
  CHECK(coinAt(b, 3, 0) == 0 && coinAt(b, 3, 1) == 1 && coinAt(b, 3, kMaxCoins) == 1);

  b = BookState{};
  openBook(b, 9);
  CHECK(!finishBook(b, "Kurz"));
  for (int i = 0; i < kPagesForSeal; ++i) pageCounted(b);
  CHECK(finishBook(b, "Alice") && b.sealPending);
  b.sealPending = 0;
  CHECK(!finishBook(b, "Alice"));  // je Buch nur eines

  CHECK(addWord(b, "Pfuhl") && !addWord(b, "Pfuhl") && !addWord(b, ""));
  CHECK(addWord(b, "Raupe") && addWord(b, "Igel") && !addWord(b, "Zeuge"));
  startWordQuest(b);
  CHECK(strcmp(b.questWord, "Pfuhl") == 0 && b.wordCount == 2 && strcmp(b.words[0], "Raupe") == 0);
  CHECK(!addWord(b, "Pfuhl"));
  char cut[6];
  copyText(cut, sizeof(cut), "aaaaü");
  CHECK(strcmp(cut, "aaaa") == 0);
  CHECK(valid(b));
}

void books() {
  BookState b{};
  openBook(b, 1);
  for (int i = 0; i < 12; ++i) pageCounted(b);
  chapterSeen(b, 2, false);
  openBook(b, 2);
  CHECK(b.bookPages == 0 && b.chapter == -1);
  for (int i = 0; i < 3; ++i) pageCounted(b);
  openBook(b, 1);
  CHECK(b.bookPages == 12 && b.chapter == 2);
  openBook(b, 2);
  CHECK(b.bookPages == 3);
  for (uint32_t id = 10; id < 10 + kPastBooks + 1; ++id) openBook(b, id);
  openBook(b, 1);
  CHECK(b.bookPages == 0);  // zu lange her

  // Auch nach vielen Büchern gibt es noch Siegel.
  b = BookState{};
  for (uint32_t id = 1; id <= kMaxSealed + 3; ++id) {
    openBook(b, id);
    for (int i = 0; i < kPagesForSeal; ++i) pageCounted(b);
    CHECK(finishBook(b, "x"));
    b.sealPending = 0;
  }
  CHECK(b.sealedCount == kMaxSealed && valid(b));
}

// Zufällige Dauerspiele: kein Ablauf darf den Stand ungültig machen.
void chaos() {
  for (uint32_t run = 1; run <= 400; ++run) {
    uint32_t seed = run * 2654435761u;
    const auto roll = [&seed](const uint32_t bound) {
      seed = seed * 1664525u + 1013904223u;
      return (seed >> 8) % bound;
    };
    State state{};
    const uint8_t points[kAttrCount] = {1, 1, 1, 1};
    createHero(state, seed, static_cast<int>(roll(kRaceCount)), static_cast<int>(roll(kClassCount)), "Zufall", points);
    BookState b{};
    if (run % 3 == 0) state.floor = static_cast<uint8_t>(roll(kEnemyCount + 1));
    if (run % 5 == 0) state.gold = 100000;
    for (int op = 0; op < 3000; ++op) {
      const uint16_t level = state.level;
      const int any = static_cast<int>(roll(14)) - 2;
      switch (roll(17)) {
        case 0:
          accept(state, any);
          break;
        case 1:
          readPages(state, roll(5) == 0 ? roll(500) : 1);
          break;
        case 2:
          collect(state);
          break;
        case 3:
          train(state, any);
          break;
        case 4:
          equip(state, any);
          break;
        case 5:
          sell(state, any);
          break;
        case 6:
          CHECK(fight(state).rounds <= kMaxRounds);
          break;
        case 7:
          CHECK(fightWarden(state, any).rounds <= kMaxRounds);
          break;
        case 8:
          giveSeal(state);
          break;
        case 9:
          openBook(b, 1 + roll(8));
          break;
        case 10:
          pageCounted(b);
          chapterSeen(b, static_cast<int>(roll(40)) - 1, roll(2));
          break;
        case 11:
          placeCoin(b, static_cast<uint16_t>(roll(3)), roll(20));
          break;
        case 12:
          takeCoin(b, static_cast<uint16_t>(roll(3)), roll(20));
          break;
        case 13:
          finishBook(b, "Ein sehr langer Buchtitel mit Umlauten äöüäöüäöüäöü");
          b.sealPending = static_cast<uint8_t>(b.sealPending && roll(2));
          break;
        case 14: {
          const char* word[] = {"a", "bb", "Donaudampfschifffahrtsgesellschaftskapitän", "Öl", "", "c"};
          addWord(b, word[roll(6)]);
          break;
        }
        case 15:
          startWordQuest(b);
          break;
        default:
          rollOffers(state);
          break;
      }
      CHECK(state.level >= level);
      CHECK(state.floor <= kEnemyCount && state.bagCount <= kBagSize && state.ink <= kInkMax);
      if (!valid(state) || !valid(b)) {
        printf("Lauf %u, Schritt %d\n", run, op);
        CHECK(false);
        return;
      }
    }
  }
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
  warden();
  book();
  books();
  chaos();
  balance();
  pages();
  printf("%s\n", failures ? "FEHLGESCHLAGEN" : "OK");
  return failures ? 1 : 0;
}
