#include "NtfyStore.h"

#include <ObfuscationUtils.h>

#include <utility>

void NtfyConfig::toJson(JsonDocument& doc) const {
  doc["server"] = server;
  doc["topics"] = topics;
  doc["password_obf"] = obfuscation::obfuscateToBase64(token);
}

bool NtfyConfig::fromJson(JsonVariantConst doc) {
  // Auch eine von Hand geschriebene Datei wird geprüft; "password" im Klartext
  // wird beim nächsten Speichern verschleiert.
  server = ntfy::normalizeServer(doc["server"] | "");
  topics = ntfy::normalizeTopics(doc["topics"] | "");
  bool needsResave = false;
  token = extractPassword(doc, needsResave);
  if (needsResave) requestResave();
  return true;
}

void NtfyInbox::bind(const NtfyConfig& config) {
  const std::string current = config.server + "/" + config.topics;
  if (source == current) return;
  source = current;
  since.clear();
  messages.clear();
}

void NtfyInbox::toJson(JsonDocument& doc) const {
  doc["source"] = source;
  doc["since"] = since;
  JsonArray array = doc["messages"].to<JsonArray>();
  for (const auto& message : messages) {
    JsonObject entry = array.add<JsonObject>();
    entry["id"] = message.id;
    entry["topic"] = message.topic;
    entry["title"] = message.title;
    entry["body"] = message.body;
    entry["time"] = message.time;
    entry["priority"] = message.priority;
    entry["read"] = message.read;
  }
}

bool NtfyInbox::fromJson(JsonVariantConst doc) {
  source = doc["source"] | "";
  since = doc["since"] | "";
  messages.clear();
  for (JsonObjectConst entry : doc["messages"].as<JsonArrayConst>()) {
    ntfy::Message message;
    message.id = entry["id"] | "";
    message.topic = entry["topic"] | "";
    message.title = entry["title"] | "";
    message.body = entry["body"] | "";
    message.time = entry["time"] | 0U;
    message.priority = entry["priority"] | 3;
    message.read = entry["read"] | false;
    ntfy::insert(messages, std::move(message));
  }
  return true;
}
