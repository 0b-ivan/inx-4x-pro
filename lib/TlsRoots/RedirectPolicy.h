#pragma once

#include <cctype>
#include <string>

// Was bei einer HTTP-Weiterleitung erlaubt ist. Ohne Arduino-Abhängigkeiten,
// damit es auf dem Host getestet werden kann.
namespace tlsroots {

inline bool isHttps(const std::string& url) {
  constexpr char PREFIX[] = "https://";
  for (size_t i = 0; i < sizeof(PREFIX) - 1; ++i) {
    if (i >= url.size() || std::tolower(static_cast<unsigned char>(url[i])) != PREFIX[i]) return false;
  }
  return true;
}

// Host samt Port, also alles zwischen "://" und dem Pfad.
inline std::string authority(const std::string& url) {
  const size_t scheme = url.find("://");
  if (scheme == std::string::npos) return {};
  const size_t start = scheme + 3;
  const size_t end = url.find_first_of("/?#", start);
  return url.substr(start, end == std::string::npos ? std::string::npos : end - start);
}

// Von https nie zurück auf unverschlüsselt.
inline bool redirectAllowed(const std::string& from, const std::string& to) { return !isHttps(from) || isHttps(to); }

// Zugangsdaten gehen nur an den Server, für den sie eingetragen wurden. Der
// Wechsel von http auf https beim selben Server zählt dazu.
inline bool mayForwardCredentials(const std::string& origin, const std::string& target) {
  if (authority(origin) != authority(target)) return false;
  return !isHttps(origin) || isHttps(target);
}

}  // namespace tlsroots
