#pragma once

#include <string>
#include <vector>

// Reiter im Nachschlage-Fenster: je Wörterbuch einer.
namespace DictTabs {

constexpr size_t MAX_TABS = 5;

// Kurze Beschriftung für die bekannten Pakete, sonst der gekürzte Ordnername.
inline std::string label(const std::string& folder) {
  if (folder == "de-wiktionary") return "Deutsch";
  if (folder == "de-wikipedia") return "Wiki";
  if (folder == "de-en") return "DE→EN";
  if (folder == "en-de") return "EN→DE";
  if (folder == "buecherwissen") return "Bücher";
  constexpr size_t MAX_BYTES = 9;
  if (folder.size() <= MAX_BYTES) return folder;
  size_t cut = MAX_BYTES;
  // Nicht mitten in einem UTF-8-Zeichen trennen.
  while (cut > 0 && (static_cast<unsigned char>(folder[cut]) & 0xC0) == 0x80) cut--;
  return folder.substr(0, cut) + "…";
}

// Das gewählte Wörterbuch zuerst, dann die übrigen in ihrer Reihenfolge.
inline std::vector<std::string> order(const std::string& selected, const std::vector<std::string>& installed) {
  std::vector<std::string> result;
  result.reserve(MAX_TABS);
  if (!selected.empty()) result.push_back(selected);
  for (const auto& name : installed) {
    if (result.size() >= MAX_TABS) break;
    if (name != selected) result.push_back(name);
  }
  return result;
}

}  // namespace DictTabs
