#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

// Erkennt Fachbegriffe unter den Wörtern einer Seite. Gespeichert sind nur
// Prüfsummen, damit das Umblättern nicht auf die SD-Karte warten muss.
class TermMarks {
 public:
  // Der Teil eines Tokens ohne Satzzeichen davor und dahinter.
  struct Core {
    size_t start;
    size_t length;
  };

  static Core core(const char* token) {
    const size_t len = strlen(token);
    size_t start = 0;
    size_t end = len;
    while (start < end) {
      const size_t skip = punctuationAt(token + start, end - start);
      if (skip == 0) break;
      start += skip;
    }
    while (end > start) {
      if (isAsciiPunctuation(token[end - 1])) {
        end--;
      } else if (end - start >= 3 && punctuationAt(token + end - 3, 3) == 3) {
        end -= 3;
      } else if (end - start >= 2 && punctuationAt(token + end - 2, 2) == 2) {
        end -= 2;
      } else {
        break;
      }
    }
    return {start, end - start};
  }

  void reserve(const size_t count) { hashes.reserve(count); }

  // Abkürzungen (ohne Kleinbuchstaben) zählen nur in genau dieser Schreibweise,
  // sonst träfe „REST“ auch den Rest.
  void add(const char* term) {
    const std::string candidate(term);
    if (candidate.size() < 2) return;
    hashes.push_back(hash(isAcronym(candidate) ? candidate : lower(candidate)));
  }

  // Nach dem letzten add().
  void finish() {
    std::sort(hashes.begin(), hashes.end());
    hashes.erase(std::unique(hashes.begin(), hashes.end()), hashes.end());
  }

  bool empty() const { return hashes.empty(); }
  size_t size() const { return hashes.size(); }

  // Der bekannte Teil eines Tokens, Länge 0 ohne Treffer. Bei „DNS-Server“ ist
  // das „DNS“: erst zählt das ganze Wort, dann jedes Glied für sich.
  Core find(const char* token) const {
    const Core whole = core(token);
    if (hashes.empty() || known(token + whole.start, whole.length)) return hashes.empty() ? Core{0, 0} : whole;
    const size_t end = whole.start + whole.length;
    for (size_t start = whole.start; start < end;) {
      size_t stop = start;
      while (stop < end && token[stop] != '-') stop++;
      if (known(token + start, stop - start)) return {start, stop - start};
      start = stop + 1;
    }
    return {0, 0};
  }

  bool matches(const char* token) const { return find(token).length > 0; }

 private:
  bool known(const char* start, const size_t length) const {
    if (length < 2) return false;
    const std::string candidate(start, length);
    if (has(candidate) || has(lower(candidate))) return true;
    // Mehrzahl und Genitiv: „APIs“, „Containers“, „Firewalls“, „Prozessoren“.
    for (const char* suffix : {"s", "es", "n", "en"}) {
      const size_t n = strlen(suffix);
      if (candidate.size() <= n + 1 || candidate.compare(candidate.size() - n, n, suffix) != 0) continue;
      const std::string stem = candidate.substr(0, candidate.size() - n);
      if (has(stem) || (!isAcronym(stem) && has(lower(stem)))) return true;
    }
    return false;
  }

  static bool isAsciiPunctuation(const char c) { return c != '\0' && strchr(".,;:!?\"'()[]{}<>-/", c) != nullptr; }

  // Länge des Satzzeichens am Anfang von p, sonst 0.
  static size_t punctuationAt(const char* p, const size_t available) {
    const auto first = static_cast<unsigned char>(p[0]);
    if (isAsciiPunctuation(p[0])) return 1;
    // „ “ – … und « »
    if (available >= 3 && first == 0xE2 && (static_cast<unsigned char>(p[1]) & 0xFE) == 0x80) return 3;
    if (available >= 2 && first == 0xC2 &&
        (static_cast<unsigned char>(p[1]) == 0xAB || static_cast<unsigned char>(p[1]) == 0xBB)) {
      return 2;
    }
    return 0;
  }

  static bool isAcronym(const std::string& candidate) {
    return std::none_of(candidate.begin(), candidate.end(), [](const char c) { return c >= 'a' && c <= 'z'; });
  }

  static std::string lower(std::string candidate) {
    for (char& c : candidate) {
      if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return candidate;
  }

  static uint32_t hash(const std::string& candidate) {
    uint32_t value = 2166136261u;
    for (const char c : candidate) value = (value ^ static_cast<unsigned char>(c)) * 16777619u;
    return value;
  }

  bool has(const std::string& candidate) const {
    return std::binary_search(hashes.begin(), hashes.end(), hash(candidate));
  }

  std::vector<uint32_t> hashes;
};
