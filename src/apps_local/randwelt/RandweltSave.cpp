#include "RandweltSave.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

namespace randwelt {
namespace {

constexpr uint32_t kMagic = 0x574E4152;  // "RANW"
constexpr uint16_t kVersion = 1;
constexpr char kTempPath[] = "/.crosspoint/randwelt.tmp";

struct Header {
  uint32_t magic;
  uint16_t version;
  uint16_t size;
  uint32_t checksum;
};

// FNV-1a über den ganzen Stand.
uint32_t checksum(const State& state) {
  const auto* bytes = reinterpret_cast<const uint8_t*>(&state);
  uint32_t hash = 2166136261u;
  for (size_t i = 0; i < sizeof(State); ++i) hash = (hash ^ bytes[i]) * 16777619u;
  return hash;
}

bool readFrom(const char* path, State& state) {
  if (!Storage.exists(path)) return false;
  HalFile file;
  if (!Storage.openFileForRead("RAND", path, file)) return false;
  Header header{};
  if (file.read(&header, sizeof(header)) != static_cast<int>(sizeof(header))) return false;
  if (header.magic != kMagic || header.version != kVersion || header.size != sizeof(State)) return false;
  if (file.read(&state, sizeof(State)) != static_cast<int>(sizeof(State))) return false;
  return header.checksum == checksum(state) && valid(state);
}

}  // namespace

bool saveExists() { return Storage.exists(kSavePath); }

bool load(State& state) {
  auto read = makeUniqueNoThrow<State>();
  if (!read) {
    LOG_ERR("RAND", "OOM: save buffer");
    return false;
  }
  // Fiel der Strom zwischen Löschen und Umbenennen aus, liegt nur die neue Datei da.
  if (!readFrom(kSavePath, *read) && !readFrom(kTempPath, *read)) return false;
  state = *read;
  return true;
}

bool save(const State& state) {
  Storage.mkdir("/.crosspoint");
  {
    HalFile file;
    if (!Storage.openFileForWrite("RAND", kTempPath, file)) return false;
    const Header header{kMagic, kVersion, sizeof(State), checksum(state)};
    if (file.write(&header, sizeof(header)) != sizeof(header) || file.write(&state, sizeof(State)) != sizeof(State)) {
      LOG_ERR("RAND", "Save write failed");
      return false;
    }
  }
  Storage.remove(kSavePath);
  return Storage.rename(kTempPath, kSavePath);
}

bool erase() {
  Storage.remove(kTempPath);
  return !Storage.exists(kSavePath) || Storage.remove(kSavePath);
}

}  // namespace randwelt
