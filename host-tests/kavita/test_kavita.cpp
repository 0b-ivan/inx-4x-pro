#include <cstdio>
#include <string>

#include "../../src/store/KavitaText.h"

namespace {
int checks = 0;
int failed = 0;
void expect(bool ok, const char* what) {
  ++checks;
  if (!ok) {
    ++failed;
    std::printf("FEHLT: %s\n", what);
  }
}
}  // namespace

int main() {
  using namespace kavita;
  std::string base, key;
  expect(splitOpdsUrl("https://books.example.org/api/opds/abc-123", base, key), "OPDS-Adresse erkannt");
  expect(base == "https://books.example.org" && key == "abc-123", "Server und Schlüssel getrennt");
  expect(splitOpdsUrl("books.local:5000/kavita/api/opds/k/", base, key), "Unterpfad und Schrägstrich");
  expect(base == "http://books.local:5000/kavita" && key == "k", "Unterpfad bleibt beim Server");
  expect(!splitOpdsUrl("https://example.org/opds", base, key), "fremder Katalog");
  expect(!splitOpdsUrl("https://example.org/api/opds/", base, key), "ohne Schlüssel");

  expect(plainText("<p>Ein <b>Garten</b>.</p>\n<p>Zwei &amp; drei</p>") == "Ein Garten . Zwei & drei", "HTML entfernt");
  expect(plainText("3 < 4 und &uuml;ber") == "3 < 4 und über", "Kleiner-Zeichen bleibt");
  expect(urlEncode("Lewis Carroll&x") == "Lewis%20Carroll%26x", "Adresse kodiert");

  Filter f;
  expect(filterBody(f, Sort::NEW) ==
             "{\"statements\":[],\"combination\":1,\"sortOptions\":{\"sortField\":4,\"isAscending\":false},"
             "\"limitTo\":0}",
         "ohne Filter, neueste zuerst");
  f.kind = Filter::Kind::YEARS;
  f.yearFrom = 2000;
  f.yearTo = 2009;
  const auto years = filterBody(f, Sort::TITLE);
  expect(years.find("\"comparison\":2,\"field\":22,\"value\":\"2000\"") != std::string::npos, "Jahr ab");
  expect(years.find("\"comparison\":4,\"field\":22,\"value\":\"2009\"") != std::string::npos, "Jahr bis");
  f.kind = Filter::Kind::NAME;
  f.text = "a\"b";
  expect(filterBody(f, Sort::TITLE).find("\"value\":\"a\\\"b\"") != std::string::npos, "Anführungszeichen maskiert");

  const std::vector<Person> people = {{1, "Catelyn Carroll"}, {2, "Lewis Carroll"}};
  expect(pickPerson(people, "lewis carroll") == 2, "genauer Name gewinnt");
  expect(pickPerson(people, "Carroll") == 1, "sonst erster Teiltreffer");
  expect(pickPerson(people, "Shaw") == 0, "kein Treffer");
  expect(pickPerson(people, "") == 0, "leerer Name");

  std::printf("kavita: %d checks, %d failed\n", checks, failed);
  return failed == 0 ? 0 : 1;
}
