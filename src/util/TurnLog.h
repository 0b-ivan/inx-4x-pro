#pragma once

// Diagnose „Umblättern greift nicht“: hält Touch-Ereignisse, die Reaktion des
// Readers und jeden Seitenaufbau in /blaettern.log fest und zeigt die Zähler
// oben auf der Seite. Nur für den Teststand, wird vor dem Merge wieder entfernt.

#include <cstddef>

class HalGPIO;

namespace turnlog {

// Aus der Hauptschleife, solange ein Reader offen ist.
void pollInput(const HalGPIO& gpio);
// Eine Zeile ins Protokoll, mit Zeitstempel.
void add(const char* format, ...) __attribute__((format(printf, 1, 2)));
// Schreibt Gesammeltes auf die Karte, sobald eine Weile nichts passiert ist.
void flushWhenIdle();
// Kurzfassung der Zähler für die Anzeige.
void summary(char* out, size_t size);
void countTurn();
void drawn(unsigned long ms);
// Zeiten im Seitenaufbau bis zum Ende der ersten Anzeige; der Rest ist Graustufen.
void phases(unsigned long prewarm, unsigned long bw, unsigned long display);

}  // namespace turnlog
