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

constexpr uint32_t kBookMagic = 0x424E4152;  // "RANB"
constexpr uint16_t kBookVersion = 1;
constexpr char kBookPath[] = "/.crosspoint/randwelt.book";
constexpr char kBookTempPath[] = "/.crosspoint/randwelt.book.tmp";

// FNV-1a über die ganze Nutzlast.
uint32_t checksum(const void* data, const size_t size) {
  const auto* bytes = static_cast<const uint8_t*>(data);
  uint32_t hash = 2166136261u;
  for (size_t i = 0; i < size; ++i) hash = (hash ^ bytes[i]) * 16777619u;
  return hash;
}

template <typename T>
bool readFrom(const char* path, const uint32_t magic, const uint16_t version, T& value) {
  if (!Storage.exists(path)) return false;
  HalFile file;
  if (!Storage.openFileForRead("RAND", path, file)) return false;
  Header header{};
  if (file.read(&header, sizeof(header)) != static_cast<int>(sizeof(header))) return false;
  if (header.magic != magic || header.version != version || header.size != sizeof(T)) return false;
  if (file.read(&value, sizeof(T)) != static_cast<int>(sizeof(T))) return false;
  return header.checksum == checksum(&value, sizeof(T)) && valid(value);
}

template <typename T>
bool loadFile(const char* path, const char* tempPath, const uint32_t magic, const uint16_t version, T& value) {
  auto read = makeUniqueNoThrow<T>();
  if (!read) {
    LOG_ERR("RAND", "OOM: save buffer");
    return false;
  }
  // Fiel der Strom zwischen Löschen und Umbenennen aus, liegt nur die neue Datei da.
  if (!readFrom(path, magic, version, *read) && !readFrom(tempPath, magic, version, *read)) return false;
  value = *read;
  return true;
}

template <typename T>
bool saveFile(const char* path, const char* tempPath, const uint32_t magic, const uint16_t version, const T& value) {
  Storage.mkdir("/.crosspoint");
  {
    HalFile file;
    if (!Storage.openFileForWrite("RAND", tempPath, file)) return false;
    const Header header{magic, version, sizeof(T), checksum(&value, sizeof(T))};
    if (file.write(&header, sizeof(header)) != sizeof(header) || file.write(&value, sizeof(T)) != sizeof(T)) {
      LOG_ERR("RAND", "Save write failed");
      return false;
    }
  }
  Storage.remove(path);
  return Storage.rename(tempPath, path);
}

bool removeIfThere(const char* path) { return !Storage.exists(path) || Storage.remove(path); }

}  // namespace

bool saveExists() { return Storage.exists(kSavePath); }

bool load(State& state) { return loadFile(kSavePath, kTempPath, kMagic, kVersion, state); }

bool save(const State& state) { return saveFile(kSavePath, kTempPath, kMagic, kVersion, state); }

bool loadBook(BookState& state) { return loadFile(kBookPath, kBookTempPath, kBookMagic, kBookVersion, state); }

bool saveBook(const BookState& state) { return saveFile(kBookPath, kBookTempPath, kBookMagic, kBookVersion, state); }

bool erase() {
  removeIfThere(kTempPath);
  removeIfThere(kBookTempPath);
  removeIfThere(kBookPath);
  return removeIfThere(kSavePath);
}

}  // namespace randwelt
