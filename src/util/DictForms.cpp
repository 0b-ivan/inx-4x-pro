#include "DictForms.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <iterator>

namespace DictForms {
namespace {

bool isWordByte(const unsigned char c) { return c >= 0x80 || std::isalnum(c) != 0; }

// Länge eines mehrbytigen Satzzeichens am Anfang von p, sonst 0.
size_t punctuationLength(const unsigned char* p, const size_t available) {
  // U+2000–U+206F: typografische Anführungszeichen und Gedankenstriche.
  if (available >= 3 && p[0] == 0xE2 && (p[1] == 0x80 || p[1] == 0x81)) return 3;
  // « » und geschütztes Leerzeichen.
  if (available >= 2 && p[0] == 0xC2 && (p[1] == 0xAB || p[1] == 0xBB || p[1] == 0xA0)) return 2;
  return 0;
}

void add(std::vector<std::string>& out, const std::string& word, std::string candidate) {
  if (candidate.size() < 2 || candidate == word) return;
  if (std::find(out.begin(), out.end(), candidate) == out.end()) out.push_back(std::move(candidate));
}

bool endsWith(const std::string& word, const char* suffix) {
  const size_t len = std::strlen(suffix);
  return word.size() > len && word.compare(word.size() - len, len, suffix) == 0;
}

// Ä Ö Ü am Wortanfang: C3 84/96/9C, klein jeweils +0x20.
std::string withUmlautInitial(std::string word, const bool upper) {
  if (word.size() < 2 || static_cast<unsigned char>(word[0]) != 0xC3) return word;
  const auto c = static_cast<unsigned char>(word[1]);
  if (upper && (c == 0xA4 || c == 0xB6 || c == 0xBC)) word[1] = static_cast<char>(c - 0x20);
  if (!upper && (c == 0x84 || c == 0x96 || c == 0x9C)) word[1] = static_cast<char>(c + 0x20);
  return word;
}

// Nimmt den letzten Umlaut zurück: Häus -> Haus, Äpfel -> Apfel.
std::string withoutUmlaut(const std::string& word) {
  for (size_t i = word.size(); i >= 2; i--) {
    if (static_cast<unsigned char>(word[i - 2]) != 0xC3) continue;
    char plain = 0;
    switch (static_cast<unsigned char>(word[i - 1])) {
      case 0xA4:
      case 0x84:
        plain = 'a';
        break;
      case 0xB6:
      case 0x96:
        plain = 'o';
        break;
      case 0xBC:
      case 0x9C:
        plain = 'u';
        break;
      default:
        continue;
    }
    std::string result = word;
    result.replace(i - 2, 2, 1, plain);
    return result;
  }
  return word;
}

}  // namespace

std::string clean(const char* word) {
  if (!word) return "";
  std::string text;
  for (const char* p = word; *p;) {
    if (static_cast<unsigned char>(p[0]) == 0xC2 && static_cast<unsigned char>(p[1]) == 0xAD) {
      p += 2;
      continue;
    }
    text.push_back(*p++);
  }

  const auto* b = reinterpret_cast<const unsigned char*>(text.data());
  size_t start = 0;
  size_t end = text.size();
  while (start < end) {
    if (const size_t n = punctuationLength(b + start, end - start)) {
      start += n;
    } else if (!isWordByte(b[start])) {
      start++;
    } else {
      break;
    }
  }
  while (end > start) {
    if (end - start >= 3 && punctuationLength(b + end - 3, 3) == 3) {
      end -= 3;
    } else if (end - start >= 2 && punctuationLength(b + end - 2, 2) == 2) {
      end -= 2;
    } else if (!isWordByte(b[end - 1])) {
      end--;
    } else {
      break;
    }
  }
  std::string result = text.substr(start, end - start);
  std::transform(result.begin(), result.end(), result.begin(),
                 [](unsigned char c) { return c >= 0x80 ? c : static_cast<unsigned char>(std::tolower(c)); });
  return result;
}

void englishVariants(const std::string& word, std::vector<std::string>& out) {
  out.clear();
  out.reserve(6);
  const size_t n = word.size();
  if (endsWith(word, "'s")) add(out, word, word.substr(0, n - 2));
  if (endsWith(word, "\xE2\x80\x99s")) add(out, word, word.substr(0, n - 4));  // U+2019
  if (endsWith(word, "ies")) add(out, word, word.substr(0, n - 3) + "y");      // stories -> story
  if (endsWith(word, "es")) add(out, word, word.substr(0, n - 2));             // boxes -> box
  if (endsWith(word, "s")) add(out, word, word.substr(0, n - 1));              // dogs -> dog
  if (endsWith(word, "ed")) {
    add(out, word, word.substr(0, n - 2));                                            // walked -> walk
    add(out, word, word.substr(0, n - 1));                                            // loved -> love
    if (n >= 4 && word[n - 3] == word[n - 4]) add(out, word, word.substr(0, n - 3));  // stopped -> stop
  }
  if (endsWith(word, "ing")) {
    add(out, word, word.substr(0, n - 3));                                            // walking -> walk
    add(out, word, word.substr(0, n - 3) + "e");                                      // making -> make
    if (n >= 5 && word[n - 4] == word[n - 5]) add(out, word, word.substr(0, n - 4));  // running -> run
  }
}

void germanVariants(const std::string& word, std::vector<std::string>& out) {
  out.clear();
  out.reserve(32);
  const size_t n = word.size();

  add(out, word, withUmlautInitial(word, false));  // Über (Satzanfang) -> über
  add(out, word, withUmlautInitial(word, true));   // äpfel -> Äpfel

  // Deklination: Häuser -> Haus, Schulen -> Schule, Kindern -> Kind.
  static constexpr const char* NOUN_SUFFIXES[] = {"n", "s", "e", "en", "er", "es", "em", "ern", "nen", "se", "sen"};
  for (const char* suffix : NOUN_SUFFIXES) {
    if (!endsWith(word, suffix)) continue;
    const std::string stem = word.substr(0, n - std::strlen(suffix));
    add(out, word, stem);
    add(out, word, withoutUmlaut(stem));
  }
  add(out, word, withoutUmlaut(word));  // Mütter -> Mutter

  // Partizip: gemacht -> machen, aufgemacht -> aufmachen, gefahren -> fahren.
  static constexpr const char* PREFIXES[] = {"",    "ab", "an",  "auf", "aus", "bei", "ein",   "mit",   "nach",
                                             "vor", "zu", "her", "hin", "um",  "weg", "durch", "unter", "zusammen"};
  for (const char* prefix : PREFIXES) {
    const size_t len = std::strlen(prefix);
    if (n < len + 5 || word.compare(0, len, prefix) != 0 || word.compare(len, 2, "ge") != 0) continue;
    const std::string rest = word.substr(len + 2);
    if (endsWith(rest, "et")) add(out, word, prefix + rest.substr(0, rest.size() - 2) + "en");
    if (endsWith(rest, "t")) {
      add(out, word, prefix + rest.substr(0, rest.size() - 1) + "en");
      add(out, word, prefix + rest.substr(0, rest.size() - 1) + "n");
    }
    if (endsWith(rest, "en")) add(out, word, prefix + rest);
  }

  // Konjugation: geht -> gehen, machte -> machen, sammelst -> sammeln.
  static constexpr const char* VERB_SUFFIXES[] = {"t",   "e",   "st",   "te",  "et",  "est",
                                                  "ten", "tet", "test", "ete", "eten"};
  for (const char* suffix : VERB_SUFFIXES) {
    if (!endsWith(word, suffix)) continue;
    const std::string stem = word.substr(0, n - std::strlen(suffix));
    if (stem.size() < 2) continue;
    add(out, word, stem + "en");
    add(out, word, stem + "n");
  }

  // Steigerung: schneller -> schnell, größten -> groß.
  static constexpr const char* DEGREE_SUFFIXES[] = {"ere",  "eren", "erer", "eres",  "ste", "sten",
                                                    "ster", "stes", "este", "esten", "ten"};
  for (const char* suffix : DEGREE_SUFFIXES) {
    if (!endsWith(word, suffix)) continue;
    const std::string stem = word.substr(0, n - std::strlen(suffix));
    add(out, word, stem);
    add(out, word, withoutUmlaut(stem));
  }
}

void joinSplitWord(const char* first, const char* second, std::string& primary, std::string& fallback) {
  const std::string head = first ? first : "";
  const std::string tail = second ? second : "";
  std::string bare = head;
  if (!bare.empty() && bare.back() == '-') bare.pop_back();

  // Kleinbuchstabe danach heißt Silbentrennung, sonst gehört der Strich zum Wort.
  const auto c0 = tail.empty() ? 0 : static_cast<unsigned char>(tail[0]);
  const auto c1 = tail.size() < 2 ? 0 : static_cast<unsigned char>(tail[1]);
  const bool lower = std::islower(c0) != 0 || (c0 == 0xC3 && c1 >= 0x9F);
  primary = (lower ? bare : head) + tail;
  fallback = (lower ? head : bare) + tail;
}

}  // namespace DictForms
