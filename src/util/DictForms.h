#pragma once

#include <string>
#include <vector>

// Wortformen für die Wörterbuchsuche. Ohne Geräteabhängigkeiten, damit
// host-tests/dictforms sie prüfen kann.
namespace DictForms {

// Entfernt Satzzeichen an den Rändern (auch „“ und »«) und weiche Trennstriche.
// ASCII wird klein geschrieben, alles andere bleibt, wie es ist.
std::string clean(const char* word);

// Ersatzformen nach einem Fehltreffer, die wahrscheinlichste zuerst. Die Formen
// sind geraten; erst der Treffer im Wörterbuch bestätigt eine.
void englishVariants(const std::string& word, std::vector<std::string>& out);
void germanVariants(const std::string& word, std::vector<std::string>& out);

// Suchbegriffe für ein am Zeilenende getrenntes Wort: erst die wahrscheinliche
// Schreibweise, dann die andere. `first` endet auf '-'.
void joinSplitWord(const char* first, const char* second, std::string& primary, std::string& fallback);

}  // namespace DictForms
