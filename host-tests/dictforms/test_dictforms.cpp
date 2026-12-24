#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "DictForms.h"

namespace {
int failures = 0;

void expect(const bool ok, const char* what) {
  if (ok) return;
  std::printf("FAIL %s\n", what);
  failures++;
}

void german(const char* word, const char* base) {
  std::vector<std::string> forms;
  DictForms::germanVariants(DictForms::clean(word), forms);
  if (std::find(forms.begin(), forms.end(), base) == forms.end()) {
    std::printf("FAIL %s -> %s\n", word, base);
    failures++;
  }
}
}  // namespace

int main() {
  expect(DictForms::clean("„Haus“,") == "haus", "deutsche Anführungszeichen");
  expect(DictForms::clean("»Haus«.") == "haus", "Guillemets");
  expect(DictForms::clean("Donau\xC2\xADschiff") == "donauschiff", "weicher Trennstrich");
  expect(DictForms::clean("Über") == "Über", "Umlaut bleibt");
  expect(DictForms::clean("…") == "", "nur Satzzeichen");
  expect(DictForms::clean("Maß") == "maß", "ß am Ende");

  german("Über", "über");
  german("äpfel", "Äpfel");
  german("Häuser", "haus");
  german("Schulen", "schule");
  german("Kindern", "kind");
  german("Mütter", "mutter");
  german("Äpfel", "apfel");
  german("Ergebnisse", "ergebnis");
  german("gemacht", "machen");
  german("aufgemacht", "aufmachen");
  german("gearbeitet", "arbeiten");
  german("gefahren", "fahren");
  german("geht", "gehen");
  german("machte", "machen");
  german("arbeiteten", "arbeiten");
  german("sammelst", "sammeln");
  german("schneller", "schnell");
  german("größten", "groß");

  std::vector<std::string> forms;
  DictForms::englishVariants("running", forms);
  expect(std::find(forms.begin(), forms.end(), "run") != forms.end(), "running -> run");

  std::string a, b;
  DictForms::joinSplitWord("Wörter-", "buch", a, b);
  expect(a == "Wörterbuch" && b == "Wörter-buch", "Silbentrennung");
  DictForms::joinSplitWord("Cloud-", "Native", a, b);
  expect(a == "Cloud-Native" && b == "CloudNative", "Bindestrichwort");
  DictForms::joinSplitWord("Ge-", "übt", a, b);
  expect(a == "Geübt", "Umlaut nach Trennung");

  if (failures) return 1;
  std::printf("dictforms: ok\n");
  return 0;
}
