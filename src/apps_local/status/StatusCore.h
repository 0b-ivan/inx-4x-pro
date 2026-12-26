#pragma once

// Status-App ohne Gerät: Liste der Endpunkte lesen, Zustände bewerten und sortieren.

#include <cstddef>
#include <string>
#include <vector>

namespace svcstatus {

constexpr size_t kMaxTargets = 16;
constexpr size_t kMaxServices = 48;
constexpr size_t kMaxNameBytes = 40;
constexpr size_t kMaxUrlBytes = 200;

// Eine Zeile der Konfiguration: Name und Adresse, die abgefragt wird.
struct Target {
  std::string name;
  std::string url;
};

enum class State : unsigned char { Nominal, Error, Unknown };

// Ein Dienst, wie er in der Liste steht.
struct Service {
  std::string name;
  State state = State::Unknown;
  int httpStatus = -1;  // -1: kein eigener Abruf, 0: keine Antwort
};

// Liest "Name = URL" je Zeile. Leere Zeilen und "#" werden übergangen; ohne
// Name steht der Host da. Zeilen ohne http(s)-Adresse zählen in rejected.
std::vector<Target> parseTargets(const std::string& text, size_t* rejected = nullptr);
std::string formatTargets(const std::vector<Target>& targets);

// Ob ein Statuswort aus einem Health-Endpunkt einen Fehler meldet
// ("down", "fail", "unhealthy" …), ohne Rücksicht auf Groß/Klein.
bool isFailureWord(const char* word);

// Fehler zuerst, dann Unbekanntes; sonst bleibt die Reihenfolge.
void sortByUrgency(std::vector<Service>& services);
size_t countState(const std::vector<Service>& services, State state);

// Die beiden JSON-Adressen einer öffentlichen Statusseite von Uptime Kuma.
struct KumaUrls {
  std::string page;        // Gruppen und Namen der Monitore
  std::string heartbeats;  // Zustände je Monitor
};
// Erkennt "https://host[/pfad]/status/<slug>"; false bei jeder anderen Adresse.
bool kumaUrls(const std::string& url, KumaUrls& out);

// Zustand aus einem Heartbeat von Uptime Kuma: 0 aus, 1 an, 2 wartend, 3 Wartung.
State kumaState(int status);

// Kürzt an einer UTF-8-Zeichengrenze.
std::string clip(const std::string& text, size_t maxBytes);

}  // namespace svcstatus
