#pragma once
#include <string>
#include <vector>

// Alles am Buchladen, was ohne Gerät prüfbar ist: Adressen, Anfragen, Texte.
namespace kavita {

struct Person {
  int id = 0;
  std::string name;
};

enum class Sort { NEW, TITLE, YEAR, RANDOM };

struct Filter {
  enum class Kind { NONE, GENRE, YEARS, WRITER, NAME };
  Kind kind = Kind::NONE;
  int id = 0;        // Genre oder Person
  int yearFrom = 0;  // beide Grenzen eingeschlossen
  int yearTo = 0;
  std::string text;   // Suchbegriff
  std::string label;  // Anzeige in der Kopfzeile
};

// Zerlegt ".../api/opds/<Schlüssel>" in Serveradresse und Schlüssel.
bool splitOpdsUrl(const std::string& url, std::string& base, std::string& key);
std::string urlEncode(const std::string& text);
// Klappentexte kommen teils als HTML.
std::string plainText(const std::string& html);
// Rumpf für POST /api/Series/all-v2.
std::string filterBody(const Filter& filter, Sort sort);
// Genauer Name vor Teiltreffer, 0 ohne Treffer.
int pickPerson(const std::vector<Person>& persons, const std::string& name);

}  // namespace kavita
