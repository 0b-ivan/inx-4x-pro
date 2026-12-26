#include "StatusCore.h"

#include <algorithm>
#include <cctype>

namespace svcstatus {
namespace {

std::string trim(const std::string& text) {
  const size_t first = text.find_first_not_of(" \t\r");
  if (first == std::string::npos) return {};
  return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
}

std::string lower(std::string text) {
  for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return text;
}

// Länge des Schemas, 0 wenn es weder http noch https ist.
size_t schemeLength(const std::string& url) {
  const std::string head = lower(url.substr(0, 8));
  if (head.rfind("https://", 0) == 0) return 8;
  if (head.rfind("http://", 0) == 0) return 7;
  return 0;
}

std::string hostOf(const std::string& url) {
  const size_t start = schemeLength(url);
  return url.substr(start, url.find_first_of("/?#", start) - start);
}

int urgency(const State state) {
  switch (state) {
    case State::Error:
      return 0;
    case State::Unknown:
      return 1;
    default:
      return 2;
  }
}

}  // namespace

std::string clip(const std::string& text, const size_t maxBytes) {
  if (text.size() <= maxBytes) return text;
  size_t end = maxBytes;
  while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) --end;
  return text.substr(0, end);
}

std::vector<Target> parseTargets(const std::string& text, size_t* rejected) {
  std::vector<Target> targets;
  size_t dropped = 0;
  for (size_t start = 0; start <= text.size();) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    const std::string line = trim(text.substr(start, end - start));
    start = end + 1;
    if (line.empty() || line[0] == '#') continue;

    std::string name;
    std::string url = line;
    // Ein "=" trennt den Namen ab, außer es gehört zur Abfrage einer nackten URL.
    const size_t equals = line.find('=');
    if (schemeLength(line) == 0 && equals != std::string::npos) {
      name = trim(line.substr(0, equals));
      url = trim(line.substr(equals + 1));
    }
    if (schemeLength(url) == 0 || url.size() > kMaxUrlBytes || url.find_first_of(" \t") != std::string::npos ||
        hostOf(url).empty() || hostOf(url).find('@') != std::string::npos || targets.size() >= kMaxTargets) {
      ++dropped;
      continue;
    }
    if (name.empty()) name = hostOf(url);
    targets.push_back({clip(name, kMaxNameBytes), url});
  }
  if (rejected) *rejected = dropped;
  return targets;
}

std::string formatTargets(const std::vector<Target>& targets) {
  std::string text;
  for (const auto& target : targets) text += target.name + " = " + target.url + "\n";
  return text;
}

bool kumaUrls(const std::string& url, KumaUrls& out) {
  std::string base = url.substr(0, url.find_first_of("?#"));
  while (!base.empty() && base.back() == '/') base.pop_back();
  const size_t mark = base.rfind("/status/");
  if (mark == std::string::npos || mark < schemeLength(base)) return false;
  const std::string slug = base.substr(mark + 8);
  if (slug.empty() || slug.find('/') != std::string::npos) return false;
  const std::string root = base.substr(0, mark);
  out.page = root + "/api/status-page/" + slug;
  out.heartbeats = root + "/api/status-page/heartbeat/" + slug;
  return true;
}

State kumaState(const int status) {
  if (status == 0) return State::Error;
  if (status == 1) return State::Nominal;
  return State::Unknown;
}

bool isFailureWord(const char* word) {
  if (!word) return false;
  const std::string value = lower(word);
  for (const char* bad : {"down", "fail", "failed", "failing", "error", "unhealthy", "critical", "offline"}) {
    if (value == bad) return true;
  }
  return false;
}

void sortByUrgency(std::vector<Service>& services) {
  std::stable_sort(services.begin(), services.end(),
                   [](const Service& a, const Service& b) { return urgency(a.state) < urgency(b.state); });
}

size_t countState(const std::vector<Service>& services, const State state) {
  return static_cast<size_t>(
      std::count_if(services.begin(), services.end(), [state](const Service& s) { return s.state == state; }));
}

}  // namespace svcstatus
