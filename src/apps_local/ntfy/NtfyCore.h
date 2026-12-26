#pragma once

// Alles am ntfy-Client, was ohne Gerät auskommt: Adressen prüfen, den
// JSON-Zeilenstrom zerlegen, Nachrichten einsortieren. Host-getestet in
// host-tests/ntfy.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace ntfy {

inline constexpr const char* kDefaultServer = "https://ntfy.sh";
inline constexpr size_t kMaxMessages = 40;
inline constexpr size_t kMaxTopics = 8;
inline constexpr size_t kMaxTitleBytes = 200;
inline constexpr size_t kMaxBodyBytes = 2000;
inline constexpr size_t kMaxLineBytes = 16 * 1024;

struct Message {
  std::string id;
  std::string topic;
  std::string title;
  std::string body;
  uint32_t time = 0;
  uint8_t priority = 3;
  bool read = false;
};

// Leer ergibt den Standardserver, eine unbrauchbare Adresse "".
std::string normalizeServer(const std::string& input);

// Kommagetrennte Liste ohne Leerzeichen und Doppelte; "" wenn ein Name ungültig
// ist, keiner übrig bleibt oder es mehr als kMaxTopics sind.
std::string normalizeTopics(const std::string& input);

// since ist eine Nachrichten-ID, "all" oder "latest"; leer bedeutet "all".
std::string pollUrl(const std::string& server, const std::string& topics, const std::string& since);

// Entfernt Zeichen, für die die Schriften keine Glyphen haben (Emoji), und kürzt
// an einer UTF-8-Grenze.
std::string displayText(const std::string& input, size_t maxBytes);

// Einsortieren nach Zeit, neueste zuerst. false, wenn die ID schon da ist oder
// die Nachricht älter als alles in einer vollen Liste ist.
bool insert(std::vector<Message>& messages, Message message);

size_t unreadCount(const std::vector<Message>& messages);

// Setzt Zeilen aus beliebig zerschnittenen Blöcken zusammen. Überlange Zeilen
// werden komplett verworfen.
class LineReader {
 public:
  using LineFn = std::function<void(const std::string&)>;
  void feed(const uint8_t* data, size_t length, const LineFn& onLine);
  void finish(const LineFn& onLine);

 private:
  std::string line_;
  bool overflow_ = false;
};

}  // namespace ntfy
