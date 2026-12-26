#pragma once

// Lesezugang für eigene Geräte (geraet/api.php): liest den Stand, ohne sich im
// Spiel anzumelden. Die Browser-Sitzung bleibt bestehen. Keine Hardware.

#include "ShakesJson.h"
#include "ShakesPages.h"

namespace shakes {

constexpr size_t kKeyLen = 64;
constexpr size_t kCodeLen = 6;
constexpr size_t kStandCap = 8192;

// Die letzte Antwort des Zugangs, so wie sie kam.
struct Stand {
  int64_t fetchedAt = 0;  // Geräteuhr, 0 unbekannt
  size_t length = 0;
  char json[kStandCap] = {};

  Json root() const { return Json::parse(json, length); }
  // Vollständig und von diesem Zugang.
  bool usable() const;
};

struct Pairing {
  char code[kCodeLen + 1] = {};
  char key[kKeyLen + 1] = {};
};

// server ist die Adresse aus dem Konto, mit oder ohne /api am Ende.
bool buildDeviceUrl(const char* server, char* out, size_t cap);
bool readPairing(const char* json, size_t length, Pairing& out);

}  // namespace shakes

namespace shakesui {

// now: Serverzeit. Tavern und Gear zeigen nur, was der Zugang kennt.
void buildDevicePage(const shakes::Stand& stand, Page page, int64_t now, PageData& out);

}  // namespace shakesui
