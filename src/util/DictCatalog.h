#pragma once

#include <cstddef>
#include <cstring>

// Regeln für den Wörterbuch-Katalog (dictionaries.json). Namen aus dem Netz
// landen als Pfad auf der SD-Karte, deshalb gilt eine enge Zeichenliste.
namespace DictCatalog {

constexpr int MANIFEST_VERSION = 1;
// Passt samt Endung in die Pfadpuffer von Dictionary und in SETTINGS.dictionaryName.
constexpr size_t MAX_NAME_LENGTH = 31;

inline bool safeName(const char* name) {
  if (!name) return false;
  const size_t len = strlen(name);
  if (len == 0 || len > MAX_NAME_LENGTH || name[0] == '.') return false;
  for (size_t i = 0; i < len; i++) {
    const char c = name[i];
    const bool ok =
        (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.';
    if (!ok) return false;
  }
  return true;
}

// Nur Dateien, die zu einem StarDict-Wörterbuch gehören.
inline bool allowedFile(const char* name) {
  if (!safeName(name)) return false;
  const size_t len = strlen(name);
  for (const char* suffix : {".ifo", ".idx", ".dict", ".dict.dz", ".syn", ".txt", ".qidx", ".sidx"}) {
    const size_t n = strlen(suffix);
    if (len > n && strcmp(name + len - n, suffix) == 0) return true;
  }
  return false;
}

}  // namespace DictCatalog
