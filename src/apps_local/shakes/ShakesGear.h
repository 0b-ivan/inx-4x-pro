#pragma once

// Ausrüstung und Rucksack aus dem Gerätezugang (geraet/api.php): anzeigen und
// die Anfragen zum Umlegen bauen. Keine Hardware.
//
// Gegenstände sind von 1 an gezählt: 1 bis 10 getragen (Platz wie im Spiel),
// 11 bis 15 Rucksack.

#include "ShakesDevice.h"

namespace shakes {

constexpr int kWorn = 10;
constexpr int kCarried = 5;

// Ist das eine Antwort mit Ausrüstung und Rucksack?
bool usableGear(const Stand& gear);
// Der Gegenstand mit dieser Nummer, leer wenn das Fach leer ist.
Json gearItem(const Stand& gear, int tap);
// Getragener Platz (1 bis 10) für diese Art, 0 wenn man sie nicht anlegt.
int wornSlot(const Json& item);
bool backpackFree(const Stand& gear);
bool mayEquip(const Stand& gear);

// Ein Zug: den Gegenstand vom Rucksack anlegen oder den getragenen ablegen.
struct Move {
  int64_t item = 0;
  int target = 0;       // Nummer des Ziels, beim Ablegen 0
  int64_t expected = 0;  // Gegenstand, der dort liegt, 0 keiner
  bool wear = false;
};
// false, wenn der Zug nicht geht.
bool planMove(const Stand& gear, int tap, Move& out);
// Formularfelder für POST ?aktion=ausruesten.
bool buildMoveBody(const Move& move, char* out, size_t cap);
// Liegt der Gegenstand jetzt am Ziel?
bool moveArrived(const Stand& gear, const Move& move);

// Adresse für die Liste (body == false) oder den Zug.
bool buildGearUrl(const char* server, bool move, char* out, size_t cap);

}  // namespace shakes

namespace shakesui {

// Schlüssel für die Absage des Servers, nullptr wenn keine eigene Meldung passt.
const char* moveError(int status, const char* error);

void buildGearPage(const shakes::Stand& gear, PageData& out);
// Ein Gegenstand mit seinen Werten, bei einem aus dem Rucksack dazu der
// getragene auf demselben Platz.
void buildGearItem(const shakes::Stand& gear, int tap, PageData& out);
// Überschrift für die Nummer: der Platz oder die Art des Gegenstands.
const char* gearTitle(const shakes::Stand& gear, int tap);

}  // namespace shakesui
