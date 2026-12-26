#pragma once

// Liest einzelne Werte aus der JSON-Antwort des Lesezugangs, ohne sie in einen
// Baum zu laden. Alles bleibt im Puffer der Antwort. Keine Hardware.

#include <cstddef>
#include <cstdint>

namespace shakes {

// Ein Wert im Puffer: Objekt, Liste, Text, Zahl, true, false oder null.
struct Json {
  const char* begin = nullptr;
  const char* end = nullptr;

  static Json parse(const char* text, size_t length);

  bool exists() const { return begin != nullptr; }
  bool isObject() const { return exists() && *begin == '{'; }
  bool isString() const { return exists() && *begin == '"'; }
  bool truth() const { return exists() && *begin == 't'; }
  // Feld eines Objekts, leer wenn es fehlt.
  Json operator[](const char* key) const;
  // Eintrag einer Liste, leer hinter dem Ende.
  Json at(int index) const;
  // Ganzzahliger Teil, 0 bei allem anderen.
  int64_t number() const;
  double real() const;
  // Text ohne Anführungszeichen, gekürzt an einer UTF-8-Grenze. Leer bei allem anderen.
  void text(char* out, size_t cap) const;
};

}  // namespace shakes
