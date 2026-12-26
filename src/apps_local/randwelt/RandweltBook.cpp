#include "RandweltBook.h"

#include <cstring>

namespace randwelt {
namespace {

Coin* findCoin(BookState& state, const uint16_t spine, const uint32_t offset) {
  for (Coin& coin : state.coins) {
    if (coin.amount && coin.book == state.book && coin.spine == spine && coin.offset == offset) return &coin;
  }
  return nullptr;
}

uint32_t mix(uint32_t value) {
  value ^= value >> 16;
  value *= 0x45d9f3bu;
  return value ^ (value >> 16);
}

}  // namespace

uint32_t bookHash(const char* path) {
  uint32_t hash = 2166136261u;
  for (; *path; ++path) hash = (hash ^ static_cast<uint8_t>(*path)) * 16777619u;
  return hash ? hash : 1;
}

void copyText(char* out, const size_t size, const char* text) {
  size_t len = strlen(text);
  if (len >= size) {
    len = size - 1;
    while (len > 0 && (static_cast<uint8_t>(text[len]) & 0xC0) == 0x80) --len;
  }
  memcpy(out, text, len);
  out[len] = '\0';
}

void openBook(BookState& state, const uint32_t book) {
  if (state.book == book) return;
  // Wer zwei Bücher abwechselnd liest, behält bei beiden Seiten und Kapitel.
  int at = 0;
  while (at < kPastBooks - 1 && state.past[at].book != book) ++at;
  const PastBook found = state.past[at].book == book ? state.past[at] : PastBook{book, 0, -1};
  for (; at > 0; --at) state.past[at] = state.past[at - 1];
  state.past[0] = state.book ? PastBook{state.book, state.bookPages, state.chapter} : PastBook{};
  state.book = book;
  state.bookPages = found.pages;
  state.chapter = found.chapter;
}

void pageCounted(BookState& state) {
  if (state.bookPages < UINT16_MAX) ++state.bookPages;
  if (state.sinceWarden < UINT16_MAX) ++state.sinceWarden;
  ++state.sinceCoin;
  // Alle fünf bis sieben Seiten eine Münze zu 1 bis 3.
  const uint32_t luck = mix(state.book + state.bookPages);
  if (state.sinceCoin >= 5 + luck % 3 && !state.coinDue && !state.hidden) {
    state.coinDue = static_cast<uint8_t>(1 + (luck >> 8) % 3);
    state.sinceCoin = 0;
  }
}

bool chapterSeen(BookState& state, const int chapter, const bool counted) {
  if (chapter < 0 || chapter <= state.chapter) return false;
  const bool finished = counted && state.chapter >= 0;
  if (finished && !state.wardenChapter && state.sinceWarden >= kPagesPerWarden) {
    state.wardenChapter = static_cast<uint16_t>(state.chapter + 1);
    state.sinceWarden = 0;
  }
  state.chapter = static_cast<int16_t>(chapter);
  return finished;
}

bool placeCoin(BookState& state, const uint16_t spine, const uint32_t offset) {
  if (!state.coinDue || state.hidden || findCoin(state, spine, offset)) return false;
  Coin* slot = &state.coins[0];
  for (Coin& coin : state.coins) {
    if (!coin.amount) {
      slot = &coin;
      break;
    }
    // Voll: die älteste Münze verfällt.
    if (static_cast<uint8_t>(state.nextOrder - coin.order) > static_cast<uint8_t>(state.nextOrder - slot->order)) {
      slot = &coin;
    }
  }
  *slot = Coin{state.book, offset, spine, state.coinDue, state.nextOrder++};
  state.coinDue = 0;
  return true;
}

int coinAt(const BookState& state, const uint16_t spine, const uint32_t offset) {
  const Coin* coin = findCoin(const_cast<BookState&>(state), spine, offset);
  return coin ? coin->amount : 0;
}

int takeCoin(BookState& state, const uint16_t spine, const uint32_t offset) {
  Coin* coin = findCoin(state, spine, offset);
  if (!coin) return 0;
  const int amount = coin->amount;
  coin->amount = 0;
  state.looseCoins = static_cast<uint16_t>(state.looseCoins + amount);
  return amount;
}

bool finishBook(BookState& state, const char* title) {
  if (state.bookPages < kPagesForSeal || state.sealPending) return false;
  for (int i = 0; i < state.sealedCount; ++i) {
    if (state.sealed[i] == state.book) return false;
  }
  // Voll: das älteste gemerkte Buch fällt heraus.
  if (state.sealedCount >= kMaxSealed) {
    memmove(state.sealed, state.sealed + 1, sizeof(state.sealed) - sizeof(state.sealed[0]));
    --state.sealedCount;
  }
  state.sealed[state.sealedCount++] = state.book;
  state.sealPending = 1;
  copyText(state.sealTitle, sizeof(state.sealTitle), title);
  return true;
}

bool addWord(BookState& state, const char* word) {
  if (!word || !*word || state.wordCount >= kMaxWords) return false;
  char copy[kWordBytes];
  copyText(copy, sizeof(copy), word);
  if (strcmp(copy, state.questWord) == 0) return false;
  for (int i = 0; i < state.wordCount; ++i) {
    if (strcmp(copy, state.words[i]) == 0) return false;
  }
  memcpy(state.words[state.wordCount++], copy, sizeof(copy));
  return true;
}

void startWordQuest(BookState& state) {
  if (!state.wordCount) return;
  memcpy(state.questWord, state.words[0], kWordBytes);
  for (int i = 0; i + 1 < state.wordCount; ++i) memcpy(state.words[i], state.words[i + 1], kWordBytes);
  --state.wordCount;
}

bool valid(const BookState& state) {
  if (state.wordCount > kMaxWords || state.sealedCount > kMaxSealed) return false;
  for (const auto& word : state.words) {
    if (!memchr(word, '\0', kWordBytes)) return false;
  }
  return memchr(state.questWord, '\0', kWordBytes) && memchr(state.sealTitle, '\0', kTitleBytes);
}

}  // namespace randwelt
