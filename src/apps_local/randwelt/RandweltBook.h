#pragma once

// Was das gelesene Buch zum Spiel beiträgt: Kapitelhüter, entlaufene Wörter,
// Buchsiegel und Münzen auf der Seite. Freistehend und ohne Heap; der Stand
// liegt in einer eigenen Datei neben dem Helden.

#include <cstddef>
#include <cstdint>

namespace randwelt {

constexpr int kMaxWords = 3;
constexpr int kWordBytes = 32;
constexpr int kMaxCoins = 12;
constexpr int kMaxSealed = 16;
constexpr int kTitleBytes = 48;
// Höchstens ein Hüter je so vielen gelesenen Seiten.
constexpr uint16_t kPagesPerWarden = 15;
// So viele Seiten muss man in einem Buch gelesen haben, damit es ein Siegel gibt.
constexpr uint16_t kPagesForSeal = 20;

// So viele zuvor gelesene Bücher behalten ihren Lesestand.
constexpr int kPastBooks = 4;

struct PastBook {
  uint32_t book;
  uint16_t pages;
  int16_t chapter;
};

struct Coin {
  uint32_t book;
  uint32_t offset;  // erstes Zeichen der Seite, übersteht den Neustart
  uint16_t spine;
  uint8_t amount;  // 0 = Platz frei
  uint8_t order;   // kleinste Zahl liegt am längsten
};

struct BookState {
  uint8_t hidden;  // Münzen und Hinweise im Buch aus
  uint8_t wordCount;
  uint8_t sealedCount;
  uint8_t sealPending;
  uint16_t wardenChapter;  // 0 = kein Hüter wartet
  uint16_t sinceWarden;
  uint16_t sinceCoin;
  uint16_t looseCoins;  // eingesammelt, noch nicht beim Helden
  uint8_t coinDue;      // Münze, die auf die nächste passende Seite kommt
  uint8_t nextOrder;
  uint16_t bookPages;
  int16_t chapter;  // weitestes Kapitel dieses Buchs
  uint32_t book;
  PastBook past[kPastBooks];  // zuletzt gelesenes vorn
  uint32_t sealed[kMaxSealed];
  char words[kMaxWords][kWordBytes];
  char questWord[kWordBytes];  // läuft gerade als Auftrag
  char sealTitle[kTitleBytes];
  Coin coins[kMaxCoins];
};

uint32_t bookHash(const char* path);
// Kopiert höchstens size-1 Bytes, ohne ein UTF-8-Zeichen zu zerschneiden.
void copyText(char* out, size_t size, const char* text);

void openBook(BookState& state, uint32_t book);
// Eine Seite wurde wirklich gelesen.
void pageCounted(BookState& state);
// Die angezeigte Seite gehört zu chapter. true, wenn ein Kapitel zu Ende ist.
bool chapterSeen(BookState& state, int chapter, bool counted);

// Legt eine fällige Münze auf diese Seite. true, wenn sie jetzt dort liegt.
bool placeCoin(BookState& state, uint16_t spine, uint32_t offset);
int coinAt(const BookState& state, uint16_t spine, uint32_t offset);
int takeCoin(BookState& state, uint16_t spine, uint32_t offset);

bool finishBook(BookState& state, const char* title);
bool addWord(BookState& state, const char* word);
// Nimmt das erste notierte Wort als Auftrag.
void startWordQuest(BookState& state);

bool valid(const BookState& state);

}  // namespace randwelt
