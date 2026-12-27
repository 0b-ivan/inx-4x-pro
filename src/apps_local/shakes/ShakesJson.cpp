#include "ShakesJson.h"

#include <cstdlib>
#include <cstring>

namespace shakes {
namespace {

const char* skipSpace(const char* p, const char* end) {
  while (p < end && (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t')) ++p;
  return p;
}

// Hinter das schließende Anführungszeichen, nullptr wenn es fehlt.
const char* skipString(const char* p, const char* end) {
  for (++p; p < end; ++p) {
    if (*p == '\\') {
      ++p;
    } else if (*p == '"') {
      return p + 1;
    }
  }
  return nullptr;
}

// Hinter den Wert, der bei p beginnt, nullptr bei abgeschnittener Eingabe.
const char* skipValue(const char* p, const char* end) {
  if (p >= end) return nullptr;
  if (*p == '"') return skipString(p, end);
  if (*p == '{' || *p == '[') {
    int depth = 0;
    while (p < end) {
      if (*p == '"') {
        p = skipString(p, end);
        if (p == nullptr) return nullptr;
        continue;
      }
      if (*p == '{' || *p == '[') ++depth;
      if (*p == '}' || *p == ']') --depth;
      ++p;
      if (depth == 0) return p;
    }
    return nullptr;
  }
  while (p < end && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\n') ++p;
  return p;
}

Json valueAt(const char* p, const char* end) {
  Json out;
  const char* after = skipValue(p, end);
  if (after != nullptr && after > p) {
    out.begin = p;
    out.end = after;
  }
  return out;
}

}  // namespace

Json Json::parse(const char* text, const size_t length) {
  const char* end = text + length;
  return valueAt(skipSpace(text, end), end);
}

Json Json::operator[](const char* key) const {
  if (!isObject()) return {};
  const size_t keyLength = strlen(key);
  const char* p = skipSpace(begin + 1, end);
  while (p < end && *p == '"') {
    const char* afterKey = skipString(p, end);
    if (afterKey == nullptr) return {};
    const bool match =
        static_cast<size_t>(afterKey - p) == keyLength + 2 && memcmp(p + 1, key, keyLength) == 0;
    p = skipSpace(afterKey, end);
    if (p >= end || *p != ':') return {};
    p = skipSpace(p + 1, end);
    const Json value = valueAt(p, end);
    if (!value.exists()) return {};
    if (match) return value;
    p = skipSpace(value.end, end);
    if (p >= end || *p != ',') return {};
    p = skipSpace(p + 1, end);
  }
  return {};
}

Json Json::at(int index) const {
  if (!exists() || *begin != '[') return {};
  const char* p = skipSpace(begin + 1, end);
  while (p < end && *p != ']') {
    const Json value = valueAt(p, end);
    if (!value.exists()) return {};
    if (index-- == 0) return value;
    p = skipSpace(value.end, end);
    if (p >= end || *p != ',') return {};
    p = skipSpace(p + 1, end);
  }
  return {};
}

int64_t Json::number() const {
  if (!exists() || (*begin != '-' && (*begin < '0' || *begin > '9'))) return 0;
  return strtoll(begin, nullptr, 10);
}

double Json::real() const {
  if (!exists() || (*begin != '-' && (*begin < '0' || *begin > '9'))) return 0;
  return strtod(begin, nullptr);
}

void Json::text(char* out, const size_t cap) const {
  if (cap == 0) return;
  out[0] = '\0';
  if (!isString()) return;
  size_t n = 0;
  bool cut = false;
  for (const char* p = begin + 1; p < end - 1; ++p) {
    char c = *p;
    if (c == '\\' && p + 1 < end - 1) {
      c = *++p;
      if (c == 'n' || c == 't' || c == 'r') {
        c = ' ';
      } else if (c == 'u') {
        // Der Server schickt Umlaute unmaskiert, \u gibt es nur für Steuerzeichen.
        p += p + 4 < end - 1 ? 4 : 0;
        c = ' ';
      }
    }
    if (n + 1 >= cap) {
      cut = true;
      break;
    }
    out[n++] = c;
  }
  // Kein halbes Zeichen stehen lassen.
  if (cut) {
    size_t lead = n;
    while (lead > 0 && (static_cast<unsigned char>(out[lead - 1]) & 0xC0) == 0x80) --lead;
    if (lead > 0 && static_cast<unsigned char>(out[lead - 1]) >= 0xC0) {
      const auto first = static_cast<unsigned char>(out[lead - 1]);
      const size_t need = first >= 0xF0 ? 4 : first >= 0xE0 ? 3 : 2;
      if (n - (lead - 1) < need) n = lead - 1;
    }
  }
  out[n] = '\0';
}

}  // namespace shakes
