#pragma once

// Messstand für das langsame Blättern: hält Eingaben, Kapitelaufbau und jeden
// Schritt des Seitenaufbaus in /blaettern.log fest. Nur für den Teststand, wird
// vor dem Merge wieder entfernt.

class HalGPIO;

namespace turnlog {

// Aus der Hauptschleife, solange ein Reader offen ist.
void pollInput(const HalGPIO& gpio);
// Eine Zeile ins Protokoll, mit Zeitstempel.
void add(const char* format, ...) __attribute__((format(printf, 1, 2)));
// Speicher und Takt zum jetzigen Zeitpunkt.
void state(const char* label);
// Schreibt Gesammeltes auf die Karte, sobald eine Weile nichts passiert ist.
void flushWhenIdle();

}  // namespace turnlog
