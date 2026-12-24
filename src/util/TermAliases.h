#pragma once

#include <string>

// Begriffe, bei denen das Wikipedia-Paket unter dem Wort selbst den falschen
// Artikel führt (z. B. „Container“ → Solaris). Nachgeschlagen wird der genannte.
namespace TermAliases {

struct Alias {
  const char* term;
  const char* article;
};

inline constexpr Alias WIKIPEDIA[] = {
    {"CLI", "Kommandozeile"},
    {"Container", "Containervirtualisierung"},
    {"CPU", "Mikroprozessor"},
    {"CSS", "Cascading Style Sheets"},
    {"CSV", "CSV (Dateiformat)"},
    {"GUI", "Grafische Benutzeroberfläche"},
    {"HDD", "Festplattenlaufwerk"},
    {"HTML", "Hypertext Markup Language"},
    {"HTTP", "Hypertext Transfer Protocol"},
    {"IDE", "Integrierte Entwicklungsumgebung"},
    {"IMAP", "Internet Message Access Protocol"},
    {"KI", "Künstliche Intelligenz"},
    {"LAN", "Local Area Network"},
    {"LLM", "Sprachmodell"},
    {"NAT", "Netzwerkadressübersetzung"},
    {"ORM", "Objektrelationale Abbildung"},
    {"PKI", "Public-Key-Infrastruktur"},
    {"Queue", "Warteschlange (Datenstruktur)"},
    {"RAM", "Random-Access Memory"},
    {"Redundanz", "Redundanz (Technik)"},
    {"SFTP", "Secure Shell"},
    {"SMB", "Server Message Block"},
    {"SSD", "Solid-State-Drive"},
    {"SSL", "Transport Layer Security"},
    {"TLS", "Transport Layer Security"},
    {"Trojaner", "Schadprogramm"},
    {"URI", "Uniform Resource Identifier"},
    {"VPN", "Virtual Private Network"},
    {"WAN", "Wide Area Network"},
    {"XML", "Extensible Markup Language"},
};

// Artikel zum Wort, auch in Mehrzahl oder Genitiv („CPUs“, „Queues“), sonst nullptr.
inline const char* wikipediaArticle(const std::string& word) {
  for (const Alias& alias : WIKIPEDIA) {
    const std::string term = alias.term;
    if (word.compare(0, term.size(), term) != 0) continue;
    const std::string suffix = word.substr(term.size());
    if (suffix.empty() || suffix == "s" || suffix == "n") return alias.article;
  }
  return nullptr;
}

}  // namespace TermAliases
