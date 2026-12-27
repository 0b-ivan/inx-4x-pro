#include "RandweltPages.h"

#include <Epub/Page.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <cstring>

#include "RandweltArt.h"
#include "RandweltBook.h"
#include "RandweltSave.h"

namespace randwelt {
namespace {

constexpr char kPagesPath[] = "/.crosspoint/randwelt.pages";
constexpr int kCoinRadius = 11;
constexpr int kTapReach = 28;

// Nur solange ein Buch offen ist und ein Held existiert.
struct Session {
  BookState book;
  PageCounter counter;
  uint32_t uncounted = 0;  // Seiten bis zur Heimkehr des Helden
  bool hasQuest = false;
  bool turned = false;  // seit dem letzten Zeichnen wurde eine Seite gelesen
  bool note = false;
  bool noteHome = false;
  uint16_t spine = 0;
  uint32_t offset = 0;
  int coinX = 0;
  int coinY = 0;
  bool coinShown = false;
};

std::unique_ptr<Session> session;

uint32_t storedPages() {
  uint32_t value = 0;
  if (!Storage.exists(kPagesPath)) return 0;
  HalFile file;
  if (!Storage.openFileForRead("RAND", kPagesPath, file)) return 0;
  if (file.read(&value, sizeof(value)) != static_cast<int>(sizeof(value))) return 0;
  return value;
}

void flush() {
  const uint32_t fresh = session->counter.take();
  if (fresh == 0) return;
  session->uncounted = session->uncounted > fresh ? session->uncounted - fresh : 0;
  const uint32_t total = storedPages() + fresh;
  HalFile file;
  if (!Storage.openFileForWrite("RAND", kPagesPath, file) || file.write(&total, sizeof(total)) != sizeof(total)) {
    LOG_ERR("RAND", "Could not store %u read pages", static_cast<unsigned>(fresh));
  }
}

void keep() {
  if (!saveBook(session->book)) LOG_ERR("RAND", "Could not store the book state");
}

bool sentenceEnd(const char* word) {
  const size_t len = strlen(word);
  if (!len) return false;
  const char last = word[len - 1];
  if (last == '.' || last == '!' || last == '?' || last == ':') return true;
  // Schließende Anführungszeichen (UTF-8) nach dem Satzzeichen.
  return len >= 3 &&
         (strcmp(word + len - 3, "“") == 0 || strcmp(word + len - 3, "”") == 0 || strcmp(word + len - 3, "…") == 0);
}

// Sucht einen freien Platz: am Rand, hinter einem Absatzende oder unter dem
// Text, nie im Satz.
bool freeSpot(const GfxRenderer& renderer, const Page& page, const int fontId, const int marginLeft,
              const int marginTop, const int marginRight, const int marginBottom, const uint32_t pick, int& outX,
              int& outY) {
  constexpr int kMaxSpots = 12;
  int xs[kMaxSpots];
  int ys[kMaxSpots];
  int count = 0;
  const auto add = [&](const int x, const int y) {
    if (count < kMaxSpots) {
      xs[count] = x;
      ys[count] = y;
      ++count;
    }
  };

  const int right = renderer.getScreenWidth() - marginRight;
  const int bottom = renderer.getScreenHeight() - marginBottom;
  const int lineHeight = renderer.getLineHeight(fontId);
  int textBottom = marginTop;
  for (const auto& element : page.elements) {
    if (element->getTag() == TAG_PageImage) return false;  // Bilder nicht übermalen
    if (element->getTag() != TAG_PageLine) continue;
    const auto& line = static_cast<const PageLine&>(*element);
    const auto& block = line.getBlock();
    if (!block || !block->valid() || block->wordCount() == 0) continue;
    const int top = marginTop + line.yPos;
    if (top + lineHeight > textBottom) textBottom = top + lineHeight;
    // Nur linksläufige Blöcke: bei RTL liegt das letzte Wort links.
    if (block->getBlockStyle().isRtl) continue;
    const uint16_t last = block->wordCount() - 1;
    const int end = marginLeft + line.xPos + block->wordXpos(last) +
                    renderer.getTextAdvanceX(fontId, block->wordText(last), block->wordStyle(last));
    if (right - end >= 4 * kCoinRadius + 16 && sentenceEnd(block->wordText(last))) {
      add(end + 3 * kCoinRadius, top + lineHeight / 2);
    }
  }
  if (bottom - textBottom >= 4 * kCoinRadius) {
    add(marginLeft + 60, textBottom + 2 * kCoinRadius);
    add(right - 60, textBottom + 2 * kCoinRadius);
  }
  if (marginLeft >= 2 * kCoinRadius + 4) add(marginLeft / 2, marginTop + kCoinRadius);
  if (marginRight >= 2 * kCoinRadius + 4) add(right + marginRight / 2, marginTop + kCoinRadius);
  if (!count) return false;
  outX = xs[pick % count];
  outY = ys[pick % count];
  return true;
}

}  // namespace

void readerOpened(const uint32_t nowMs, const char* path) {
  session.reset();
  if (!saveExists()) return;
  session = makeUniqueNoThrow<Session>();
  auto hero = makeUniqueNoThrow<State>();
  if (!session || !hero) {
    LOG_ERR("RAND", "OOM: reader session");
    session.reset();
    return;
  }
  session->counter.open(nowMs);
  if (!loadBook(session->book)) session->book = BookState{};
  openBook(session->book, bookHash(path));
  if (load(*hero)) {
    const uint32_t stored = storedPages();
    if (hero->hasReport) {
      session->hasQuest = true;
    } else if (hero->hasQuest) {
      session->hasQuest = true;
      const uint32_t left = hero->quest.need - hero->quest.have;
      session->uncounted = left > stored ? left - stored : 0;
    }
  }
}

void readerTurned(const bool forward, const uint32_t nowMs) {
  if (!session) return;
  session->note = false;
  if (session->counter.turn(forward, nowMs)) {
    session->turned = true;
    pageCounted(session->book);
    if (session->counter.count() >= kFlushEvery) flush();
  }
}

void readerClosed() {
  if (!session) return;
  flush();
  keep();
  session.reset();
}

void readerPage(const GfxRenderer& renderer, const Page& page, const int fontId, const int marginLeft,
                const int marginTop, const int marginRight, const int marginBottom, const uint16_t spine,
                const int chapter) {
  if (!session) return;
  Session& s = *session;
  const bool counted = s.turned;
  s.turned = false;
  s.spine = spine;
  s.offset = page.visibleTextOffset;
  s.coinShown = false;

  const bool warden = s.book.wardenChapter != 0;
  const bool chapterDone = chapterSeen(s.book, chapter, counted);
  if (s.book.hidden) return;
  if (chapterDone) {
    s.noteHome = s.hasQuest && s.counter.count() >= s.uncounted;
    s.note = s.noteHome || s.book.wardenChapter != 0;
    if (!warden && s.book.wardenChapter) keep();
  }

  // Eine fällige Münze kommt nur auf eine frisch gelesene Seite mit Platz.
  const uint32_t pick = s.offset * 31 + spine;
  int x = 0;
  int y = 0;
  const bool room = freeSpot(renderer, page, fontId, marginLeft, marginTop, marginRight, marginBottom, pick, x, y);
  if (room && counted && placeCoin(s.book, spine, s.offset)) keep();
  const int amount = coinAt(s.book, spine, s.offset);
  if (!amount || !room) return;
  const Sketch sketch(renderer);
  sketch.circle(x, y, kCoinRadius, 3);
  sketch.circle(x, y, kCoinRadius / 2, 2);
  s.coinX = x;
  s.coinY = y;
  s.coinShown = true;
}

bool readerTapCoin(const int x, const int y) {
  if (!session || !session->coinShown) return false;
  Session& s = *session;
  if (x < s.coinX - kTapReach || x > s.coinX + kTapReach || y < s.coinY - kTapReach || y > s.coinY + kTapReach) {
    return false;
  }
  if (!takeCoin(s.book, s.spine, s.offset)) return false;
  s.coinShown = false;
  keep();
  return true;
}

const char* readerNote() {
  if (!session || !session->note) return nullptr;
  return session->noteHome ? "Dein Held ist zurück >" : "Der Hüter wartet >";
}

void readerFinished(const char* title) {
  if (session && finishBook(session->book, title)) keep();
}

void wordLookedUp(const char* word) {
  if (session && addWord(session->book, word)) keep();
}

uint32_t takeStoredPages() {
  const uint32_t value = storedPages();
  if (value > 0) Storage.remove(kPagesPath);
  return value;
}

}  // namespace randwelt
