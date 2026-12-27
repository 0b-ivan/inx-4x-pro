#pragma once

// Vergangene Kämpfe aus dem Gerätezugang: Liste und Wiedergabe Schlag für
// Schlag. Keine Hardware.

#include "ShakesDevice.h"

namespace shakes {

constexpr int kFightsShown = 14;
// Ein Kampf mit vielen Runden (Festung) ist einige zehn Kilobyte groß.
constexpr size_t kFightCap = 48 * 1024;
constexpr int kLogLines = 6;

// Nummer des Kampfs in Zeile `row` (ab 1), 0 wenn es sie nicht gibt.
int64_t fightId(const Stand& list, int row);

struct Fighter {
  char name[40] = {};
  int64_t level = 0;
  int64_t life = 0;
  int64_t lifeMax = 0;
  int klasse = 0;
  int monster = 0;
  bool player = false;
  bool hurt = false;  // hat bei diesem Schritt Leben verloren
};

// Welches Bild zu einem Kämpfer gehört (Regeln aus ZUORDNUNG.md). table ist
// zuordnung.json, ohne sie bleiben Monster "unbekannt".
const char* figureFor(const Fighter& who, const Json& table);
// Schauen die Bilder dieser Figur nach links?
bool facesLeft(const char* figure);

// Ein Schritt der Wiedergabe. Schritt 0 ist der Anfang der ersten Runde.
struct Frame {
  Fighter fighters[2];  // 0 die eigene Seite
  char log[kLogLines][80] = {};  // die letzten Schritte, der neueste zuletzt
  int lines = 0;
  int round = 0;  // ab 1
  int rounds = 0;
  bool done = false;  // letzter Schritt
  bool won = false;
};

// Zahl der Schritte, 0 wenn die Antwort kein Kampf ist.
int fightSteps(const Json& fight);
void fightFrame(const Json& fight, int step, Frame& out);

bool buildFightsUrl(const char* server, int64_t id, char* out, size_t cap);

}  // namespace shakes

namespace shakesui {

// Name der Kampfart für Liste und Überschrift.
const char* fightKind(const shakes::Json& fight);
void buildFightList(const shakes::Stand& list, PageData& out);
// Die Beute nach dem letzten Schlag.
void buildLoot(const shakes::Json& fight, PageData& out);

}  // namespace shakesui
