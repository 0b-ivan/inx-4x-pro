#include "StatusSync.h"

#include <ArduinoJson.h>
#include <Logging.h>

#include <string>
#include <utility>

#include "network/HttpDownloader.h"

namespace svcstatus {
namespace {

// Ein toter Dienst soll die Liste nicht eine Minute aufhalten.
constexpr int kTimeoutMs = 8000;
// Uptime Kuma liefert je Monitor 100 Heartbeats, rund 7 KB.
constexpr size_t kMaxBodyBytes = 384 * 1024;

void add(std::vector<Service>& out, const std::string& name, const State state, const int httpStatus = -1) {
  if (out.size() < kMaxServices) out.push_back({clip(name, kMaxNameBytes), state, httpStatus});
}

State stateOf(JsonObjectConst entry) {
  if (entry["ok"].is<bool>()) return entry["ok"].as<bool>() ? State::Nominal : State::Error;
  if (entry["status"].is<const char*>())
    return isFailureWord(entry["status"].as<const char*>()) ? State::Error : State::Nominal;
  return State::Unknown;
}

// GET /api/v1/endpoints/statuses von Gatus: je Endpunkt die Ergebnisse, das neueste zuletzt.
bool addGatus(JsonArrayConst endpoints, std::vector<Service>& out) {
  bool found = false;
  for (JsonObjectConst endpoint : endpoints) {
    if (!endpoint["name"].is<const char*>() || !endpoint["results"].is<JsonArrayConst>()) continue;
    const JsonArrayConst results = endpoint["results"];
    State state = State::Unknown;
    for (JsonObjectConst result : results) state = (result["success"] | false) ? State::Nominal : State::Error;
    std::string name = endpoint["group"] | "";
    if (!name.empty()) name += "/";
    name += endpoint["name"].as<const char*>();
    add(out, name, state);
    found = true;
  }
  return found;
}

bool addServiceList(JsonArrayConst services, std::vector<Service>& out) {
  bool found = false;
  for (JsonObjectConst service : services) {
    if (!service["name"].is<const char*>()) continue;
    add(out, service["name"].as<const char*>(), stateOf(service));
    found = true;
  }
  return found;
}

// Antwortet ein anderer Host, ist es meist eine Anmeldeseite: dann sagt die
// Antwort nichts über den Dienst.
struct Reply {
  std::string body;
  int status = 0;
  bool ok = false;
  bool tooLarge = false;
  bool redirectedAway = false;
};

Reply get(const std::string& url) {
  Reply reply;
  HttpDownloader::setTimeoutMs(kTimeoutMs);
  reply.ok = HttpDownloader::fetchUrl(url, [&reply](const uint8_t* data, const size_t length) {
    // Von einer großen Startseite zählt nur, dass sie kommt.
    if (reply.body.size() + length > kMaxBodyBytes)
      reply.tooLarge = true;
    else if (!reply.tooLarge)
      reply.body.append(reinterpret_cast<const char*>(data), length);
    return true;
  });
  HttpDownloader::setTimeoutMs(0);
  reply.status = HttpDownloader::lastStatus();
  reply.redirectedAway = HttpDownloader::lastLeftHost();
  return reply;
}

// Antwort, die nicht ausgewertet werden kann; true, wenn das schon eingetragen ist.
bool addFailure(const Target& target, const Reply& reply, std::vector<Service>& out) {
  if (reply.redirectedAway) {
    add(out, target.name, State::Unknown);
    return true;
  }
  if (reply.ok) return false;
  LOG_INF("STAT", "%s: HTTP %d", target.name.c_str(), reply.status);
  add(out, target.name, State::Error, reply.status == 200 ? 0 : reply.status);
  return true;
}

void checkKuma(const Target& target, const KumaUrls& urls, std::vector<Service>& out) {
  Reply page = get(urls.page);
  if (addFailure(target, page, out)) return;
  Reply beats = get(urls.heartbeats);
  if (addFailure(target, beats, out)) return;

  JsonDocument pageFilter;
  pageFilter["publicGroupList"][0]["monitorList"][0]["id"] = true;
  pageFilter["publicGroupList"][0]["monitorList"][0]["name"] = true;
  JsonDocument beatFilter;
  beatFilter["heartbeatList"]["*"][0]["status"] = true;

  JsonDocument monitors;
  JsonDocument states;
  bool found = false;
  if (!page.tooLarge && !beats.tooLarge &&
      !deserializeJson(monitors, page.body, DeserializationOption::Filter(pageFilter)) &&
      !deserializeJson(states, beats.body, DeserializationOption::Filter(beatFilter))) {
    for (JsonObjectConst group : monitors["publicGroupList"].as<JsonArrayConst>()) {
      for (JsonObjectConst monitor : group["monitorList"].as<JsonArrayConst>()) {
        const std::string id = std::to_string(monitor["id"] | 0);
        State state = State::Unknown;
        // Der neueste Heartbeat steht am Ende.
        for (JsonObjectConst beat : states["heartbeatList"][id].as<JsonArrayConst>())
          state = kumaState(beat["status"] | -1);
        add(out, monitor["name"] | id.c_str(), state);
        found = true;
      }
    }
  }
  if (!found) add(out, target.name, State::Unknown);
}

}  // namespace

void check(const Target& target, std::vector<Service>& out) {
  KumaUrls kuma;
  if (kumaUrls(target.url, kuma)) {
    checkKuma(target, kuma, out);
    return;
  }

  const Reply reply = get(target.url);
  if (addFailure(target, reply, out)) return;

  JsonDocument doc;
  if (!reply.tooLarge && !deserializeJson(doc, reply.body)) {
    if (doc.is<JsonArrayConst>() && addGatus(doc.as<JsonArrayConst>(), out)) return;
    if (addServiceList(doc["services"].as<JsonArrayConst>(), out)) return;
    if ((doc["status"].is<const char*>() && isFailureWord(doc["status"].as<const char*>())) ||
        (doc["ok"].is<bool>() && !doc["ok"].as<bool>())) {
      add(out, target.name, State::Error, reply.status);
      return;
    }
  }
  add(out, target.name, State::Nominal, reply.status);
}

}  // namespace svcstatus
