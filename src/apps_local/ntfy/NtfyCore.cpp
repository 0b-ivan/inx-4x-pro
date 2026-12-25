#include "NtfyCore.h"

#include <algorithm>
#include <cctype>

namespace ntfy {
namespace {

std::string trim(const std::string& value) {
  const size_t first = value.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) return {};
  const size_t last = value.find_last_not_of(" \t\r\n");
  return value.substr(first, last - first + 1);
}

bool validTopic(const std::string& topic) {
  if (topic.empty() || topic.size() > 64) return false;
  return std::all_of(topic.begin(), topic.end(),
                     [](const unsigned char c) { return std::isalnum(c) || c == '-' || c == '_'; });
}

size_t sequenceLength(const unsigned char lead) {
  if (lead < 0x80) return 1;
  if ((lead & 0xE0) == 0xC0) return 2;
  if ((lead & 0xF0) == 0xE0) return 3;
  if ((lead & 0xF8) == 0xF0) return 4;
  return 0;
}

}  // namespace

std::string normalizeServer(const std::string& input) {
  std::string server = trim(input);
  if (server.empty()) return kDefaultServer;
  if (server.find("://") == std::string::npos) server = "https://" + server;
  if (server.rfind("https://", 0) != 0 && server.rfind("http://", 0) != 0) return {};
  const size_t host = server.find("://") + 3;
  if (server.size() <= host || server[host] == '/') return {};
  while (server.back() == '/') server.pop_back();
  if (server.find_first_of(" \t\r\n?#@") != std::string::npos) return {};
  return server;
}

std::string normalizeTopics(const std::string& input) {
  std::vector<std::string> topics;
  size_t start = 0;
  while (start <= input.size()) {
    size_t end = input.find(',', start);
    if (end == std::string::npos) end = input.size();
    const std::string topic = trim(input.substr(start, end - start));
    start = end + 1;
    if (topic.empty()) continue;
    if (!validTopic(topic)) return {};
    if (std::find(topics.begin(), topics.end(), topic) == topics.end()) topics.push_back(topic);
  }
  if (topics.size() > kMaxTopics) return {};
  std::string joined;
  for (const auto& topic : topics) {
    if (!joined.empty()) joined += ',';
    joined += topic;
  }
  return joined;
}

std::string pollUrl(const std::string& server, const std::string& topics, const std::string& since) {
  return server + "/" + topics + "/json?poll=1&since=" + (since.empty() ? std::string("all") : since);
}

std::string displayText(const std::string& input, const size_t maxBytes) {
  static constexpr char kEllipsis[] = "\xE2\x80\xA6";
  std::string out;
  out.reserve(std::min(input.size(), maxBytes + sizeof(kEllipsis)));
  size_t i = 0;
  while (i < input.size()) {
    const auto lead = static_cast<unsigned char>(input[i]);
    const size_t length = sequenceLength(lead);
    if (length == 0 || i + length > input.size()) {
      ++i;
      continue;
    }
    // Vierbyte-Zeichen sind fast nur Emoji; dazu Symbole U+2600..U+27BF, der
    // Variantenwähler U+FE0F und der Zero-Width-Joiner U+200D.
    bool drop = length == 4;
    if (length == 3) {
      const uint32_t code = (static_cast<uint32_t>(lead & 0x0F) << 12) |
                            (static_cast<uint32_t>(input[i + 1] & 0x3F) << 6) |
                            static_cast<uint32_t>(input[i + 2] & 0x3F);
      drop = (code >= 0x2600 && code <= 0x27BF) || code == 0xFE0F || code == 0x200D;
    }
    const bool control = length == 1 && lead < 0x20 && lead != '\n';
    if (!drop) {
      if (out.size() + length > maxBytes) {
        out += kEllipsis;
        break;
      }
      if (control)
        out += ' ';
      else
        out.append(input, i, length);
    }
    i += length;
  }
  return trim(out);
}

bool insert(std::vector<Message>& messages, Message message) {
  if (message.id.empty()) return false;
  for (const auto& existing : messages) {
    if (existing.id == message.id) return false;
  }
  const auto position = std::find_if(messages.begin(), messages.end(),
                                     [&message](const Message& other) { return other.time <= message.time; });
  if (position == messages.end() && messages.size() >= kMaxMessages) return false;
  messages.insert(position, std::move(message));
  if (messages.size() > kMaxMessages) messages.pop_back();
  return true;
}

size_t unreadCount(const std::vector<Message>& messages) {
  return static_cast<size_t>(
      std::count_if(messages.begin(), messages.end(), [](const Message& message) { return !message.read; }));
}

void LineReader::feed(const uint8_t* data, const size_t length, const LineFn& onLine) {
  for (size_t i = 0; i < length; ++i) {
    const char c = static_cast<char>(data[i]);
    if (c == '\n') {
      finish(onLine);
    } else if (!overflow_) {
      if (line_.size() >= kMaxLineBytes) {
        overflow_ = true;
        line_.clear();
      } else {
        line_ += c;
      }
    }
  }
}

void LineReader::finish(const LineFn& onLine) {
  if (!overflow_ && !line_.empty()) onLine(line_);
  line_.clear();
  overflow_ = false;
}

}  // namespace ntfy
