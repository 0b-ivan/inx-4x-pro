#include "NtfySync.h"

#include <ArduinoJson.h>
#include <Logging.h>

#include <cstring>
#include <utility>

#include "network/HttpDownloader.h"

namespace ntfy {

FetchResult fetch(const std::string& server, const std::string& topics, const std::string& token,
                  const std::string& since) {
  FetchResult result;
  LineReader reader;
  uint32_t newest = 0;
  const auto onLine = [&result, &newest](const std::string& line) {
    JsonDocument doc;
    if (deserializeJson(doc, line) || strcmp(doc["event"] | "", "message") != 0) return;
    Message message;
    message.id = doc["id"] | "";
    message.topic = doc["topic"] | "";
    message.time = doc["time"] | 0U;
    message.priority = doc["priority"] | 3;
    message.title = displayText(doc["title"] | "", kMaxTitleBytes);
    message.body = displayText(doc["message"] | "", kMaxBodyBytes);
    if (message.time >= newest) {
      newest = message.time;
      result.lastId = message.id;
    }
    insert(result.messages, std::move(message));
  };

  // Ein Zugriffstoken geht als Basic-Auth-Passwort ohne Benutzernamen mit.
  result.ok = HttpDownloader::fetchUrl(
      pollUrl(server, topics, since),
      [&reader, &onLine](const uint8_t* data, const size_t length) {
        reader.feed(data, length, onLine);
        return true;
      },
      "", token);
  reader.finish(onLine);
  result.status = HttpDownloader::lastStatus();
  if (!result.ok) LOG_ERR("NTFY", "fetch failed (HTTP %d)", result.status);
  return result;
}

}  // namespace ntfy
