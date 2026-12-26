#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

#include "NtfyCore.h"

using namespace ntfy;

int main() {
  assert(normalizeServer("") == "https://ntfy.sh");
  assert(normalizeServer(" ntfy.example.org/ ") == "https://ntfy.example.org");
  assert(normalizeServer("http://10.0.0.5:8080") == "http://10.0.0.5:8080");
  assert(normalizeServer("ftp://x").empty());
  assert(normalizeServer("https://").empty());
  assert(normalizeServer("https://user@host").empty());

  assert(normalizeTopics(" alerts, backup ,alerts,") == "alerts,backup");
  assert(normalizeTopics("").empty());
  assert(normalizeTopics("a/b").empty());
  assert(normalizeTopics("a,b,c,d,e,f,g,h,i").empty());
  assert(normalizeTopics(std::string(65, 'a')).empty());

  assert(pollUrl("https://ntfy.sh", "a,b", "") == "https://ntfy.sh/a,b/json?poll=1&since=all");
  assert(pollUrl("https://ntfy.sh", "a", "xY1") == "https://ntfy.sh/a/json?poll=1&since=xY1");

  assert(displayText("Grün \xF0\x9F\x9A\x80 ok \xE2\x9C\x85", 100) == "Grün  ok");
  assert(displayText("a\tb\r\nc", 100) == "a b \nc");
  assert(displayText("ää", 3) == "ä\xE2\x80\xA6");
  assert(displayText("abc\xE2", 100) == "abc");

  std::vector<Message> messages;
  assert(insert(messages, {"b", "t", "", "", 20}));
  assert(insert(messages, {"a", "t", "", "", 10}));
  assert(insert(messages, {"c", "t", "", "", 30}));
  assert(!insert(messages, {"b", "t", "", "", 99}));
  assert(!insert(messages, {"", "t", "", "", 99}));
  assert(messages[0].id == "c" && messages[1].id == "b" && messages[2].id == "a");
  messages[0].read = true;
  assert(unreadCount(messages) == 2);
  for (size_t i = messages.size(); i < kMaxMessages; ++i)
    assert(insert(messages, {std::to_string(i), "t", "", "", 100}));
  assert(!insert(messages, {"old", "t", "", "", 1}));
  assert(insert(messages, {"new", "t", "", "", 200}));
  assert(messages.size() == kMaxMessages && messages.front().id == "new" && messages.back().id != "a");

  LineReader reader;
  std::vector<std::string> lines;
  const auto collect = [&lines](const std::string& line) { lines.push_back(line); };
  const std::string stream = "one\ntw";
  reader.feed(reinterpret_cast<const uint8_t*>(stream.data()), stream.size(), collect);
  const std::string rest = "o\n" + std::string(kMaxLineBytes + 1, 'x') + "\n\nlast";
  reader.feed(reinterpret_cast<const uint8_t*>(rest.data()), rest.size(), collect);
  reader.finish(collect);
  assert((lines == std::vector<std::string>{"one", "two", "last"}));

  std::puts("ntfy: ok");
}
