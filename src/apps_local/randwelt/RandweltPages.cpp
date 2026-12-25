#include "RandweltPages.h"

#include <HalStorage.h>
#include <Logging.h>

#include <cstring>

#include "RandweltSave.h"

namespace randwelt {
namespace {

constexpr char kPagesPath[] = "/.crosspoint/randwelt.pages";

PageCounter counter;
bool playing = false;

uint32_t storedPages() {
  char buffer[4] = {};
  if (!Storage.exists(kPagesPath)) return 0;
  HalFile file;
  if (!Storage.openFileForRead("RAND", kPagesPath, file)) return 0;
  if (file.read(buffer, sizeof(buffer)) != static_cast<int>(sizeof(buffer))) return 0;
  uint32_t value = 0;
  memcpy(&value, buffer, sizeof(value));
  return value;
}

void flush() {
  const uint32_t fresh = counter.take();
  if (fresh == 0) return;
  const uint32_t total = storedPages() + fresh;
  HalFile file;
  if (!Storage.openFileForWrite("RAND", kPagesPath, file) || file.write(&total, sizeof(total)) != sizeof(total)) {
    LOG_ERR("RAND", "Could not store %u read pages", static_cast<unsigned>(fresh));
  }
}

}  // namespace

void readerOpened(const uint32_t nowMs) {
  playing = Storage.exists(kSavePath);
  counter.open(nowMs);
}

void readerTurned(const bool forward, const uint32_t nowMs) {
  if (!playing) return;
  counter.turn(forward, nowMs);
  if (counter.count() >= kFlushEvery) flush();
}

void readerClosed() {
  if (playing) flush();
  playing = false;
}

uint32_t takeStoredPages() {
  const uint32_t value = storedPages();
  if (value > 0) Storage.remove(kPagesPath);
  return value;
}

}  // namespace randwelt
