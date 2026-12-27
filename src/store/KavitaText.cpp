#include "KavitaText.h"

#include <cctype>
#include <cstdio>
#include <cstring>

namespace kavita {
namespace {

std::string lower(const std::string& s) {
  std::string out = s;
  for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

std::string jsonEscape(const std::string& s) {
  std::string out;
  for (const char c : s) {
    if (c == '"' || c == '\\') out += '\\';
    if (static_cast<unsigned char>(c) >= 0x20) out += c;
  }
  return out;
}

// Feldnummern aus Kavitas SeriesFilterField, Vergleiche aus FilterComparison.
constexpr int FIELD_NAME = 1;
constexpr int FIELD_WRITERS = 17;
constexpr int FIELD_GENRES = 18;
constexpr int FIELD_YEAR = 22;
constexpr int EQUAL = 0;
constexpr int GREATER_EQUAL = 2;
constexpr int LESS_EQUAL = 4;
constexpr int CONTAINS = 5;
constexpr int MATCHES = 7;

std::string statement(int comparison, int field, const std::string& value) {
  return "{\"comparison\":" + std::to_string(comparison) + ",\"field\":" + std::to_string(field) + ",\"value\":\"" +
         jsonEscape(value) + "\"}";
}

struct Entity {
  const char* name;
  const char* text;
};
constexpr Entity ENTITIES[] = {{"&amp;", "&"},   {"&lt;", "<"},    {"&gt;", ">"},    {"&quot;", "\""},
                               {"&#39;", "'"},   {"&apos;", "'"},  {"&nbsp;", " "},  {"&hellip;", "…"},
                               {"&ndash;", "–"}, {"&mdash;", "—"}, {"&bdquo;", "„"}, {"&ldquo;", "“"},
                               {"&rdquo;", "”"}, {"&auml;", "ä"},  {"&ouml;", "ö"},  {"&uuml;", "ü"},
                               {"&Auml;", "Ä"},  {"&Ouml;", "Ö"},  {"&Uuml;", "Ü"},  {"&szlig;", "ß"}};

}  // namespace

bool splitOpdsUrl(const std::string& url, std::string& base, std::string& key) {
  static const char marker[] = "/api/opds/";
  const size_t at = url.find(marker);
  if (at == std::string::npos) return false;
  const size_t start = at + sizeof(marker) - 1;
  const size_t end = url.find_first_of("/?#", start);
  base = url.substr(0, at);
  if (base.find("://") == std::string::npos) base = "http://" + base;
  key = url.substr(start, end == std::string::npos ? std::string::npos : end - start);
  return !key.empty();
}

std::string urlEncode(const std::string& text) {
  std::string out;
  out.reserve(text.size() * 3);
  for (const unsigned char c : text) {
    if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
      out += static_cast<char>(c);
    } else {
      char hex[4];
      snprintf(hex, sizeof(hex), "%%%02X", c);
      out += hex;
    }
  }
  return out;
}

std::string plainText(const std::string& html) {
  std::string out;
  out.reserve(html.size());
  bool space = false;
  const auto put = [&out, &space](const char* s, size_t n) {
    if (space && !out.empty()) out += ' ';
    space = false;
    out.append(s, n);
  };
  for (size_t i = 0; i < html.size();) {
    const char c = html[i];
    // Nur was wie ein Tag aussieht: "3 < 4" bleibt stehen.
    if (c == '<' && i + 1 < html.size() &&
        (std::isalpha(static_cast<unsigned char>(html[i + 1])) || html[i + 1] == '/' || html[i + 1] == '!')) {
      const size_t end = html.find('>', i);
      if (end == std::string::npos) break;
      space = true;
      i = end + 1;
      continue;
    }
    if (c == ' ' || c == '\n' || c == '\r' || c == '\t') {
      space = true;
      ++i;
      continue;
    }
    if (c == '&') {
      bool found = false;
      for (const auto& e : ENTITIES) {
        const size_t n = std::strlen(e.name);
        if (html.compare(i, n, e.name) == 0) {
          if (std::strcmp(e.text, " ") == 0) {
            space = true;
          } else {
            put(e.text, std::strlen(e.text));
          }
          i += n;
          found = true;
          break;
        }
      }
      if (found) continue;
    }
    put(&html[i], 1);
    ++i;
  }
  return out;
}

std::string filterBody(const Filter& filter, Sort sort) {
  std::string statements;
  switch (filter.kind) {
    case Filter::Kind::NONE:
      break;
    case Filter::Kind::GENRE:
      statements = statement(CONTAINS, FIELD_GENRES, std::to_string(filter.id));
      break;
    case Filter::Kind::WRITER:
      statements = statement(CONTAINS, FIELD_WRITERS, std::to_string(filter.id));
      break;
    case Filter::Kind::NAME:
      statements = statement(MATCHES, FIELD_NAME, filter.text);
      break;
    case Filter::Kind::YEARS:
      if (filter.yearFrom == filter.yearTo) {
        statements = statement(EQUAL, FIELD_YEAR, std::to_string(filter.yearFrom));
      } else {
        statements = statement(GREATER_EQUAL, FIELD_YEAR, std::to_string(filter.yearFrom)) + "," +
                     statement(LESS_EQUAL, FIELD_YEAR, std::to_string(filter.yearTo));
      }
      break;
  }
  // SeriesSortField: 1 Titel, 4 neueste Datei, 6 Erscheinungsjahr, 9 Zufall.
  const int field = sort == Sort::TITLE ? 1 : sort == Sort::YEAR ? 6 : sort == Sort::RANDOM ? 9 : 4;
  const char* ascending = sort == Sort::TITLE ? "true" : "false";
  return "{\"statements\":[" + statements +
         "],\"combination\":1,\"sortOptions\":{\"sortField\":" + std::to_string(field) +
         ",\"isAscending\":" + ascending + "},\"limitTo\":0}";
}

int pickPerson(const std::vector<Person>& persons, const std::string& name) {
  const std::string want = lower(name);
  if (want.empty()) return 0;
  for (const auto& p : persons) {
    if (lower(p.name) == want) return p.id;
  }
  for (const auto& p : persons) {
    if (lower(p.name).find(want) != std::string::npos) return p.id;
  }
  return 0;
}

}  // namespace kavita
