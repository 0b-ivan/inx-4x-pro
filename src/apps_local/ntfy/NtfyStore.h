#pragma once

// Was der ntfy-Client auf der SD-Karte hält: Zugang und die letzten Nachrichten.

#include <ArduinoJson.h>
#include <PersistableStore.h>

#include <string>
#include <vector>

#include "NtfyCore.h"

class NtfyConfig : public PersistableStore<NtfyConfig> {
  friend class PersistableStore<NtfyConfig>;

 public:
  std::string server = ntfy::kDefaultServer;
  std::string topics;  // kommagetrennt
  std::string token;   // auf der Karte verschleiert

  bool configured() const { return !server.empty() && !topics.empty(); }

  static const char* getFilePath() { return "/.crosspoint/ntfy.json"; }
  void toJson(JsonDocument& doc) const;
  bool fromJson(JsonVariantConst doc);
};

class NtfyInbox : public PersistableStore<NtfyInbox> {
  friend class PersistableStore<NtfyInbox>;

 public:
  std::string source;  // Server und Topics, zu denen die Nachrichten gehören
  std::string since;   // ID der zuletzt gesehenen Nachricht
  std::vector<ntfy::Message> messages;

  // Verwirft alles, wenn sich Server oder Topics geändert haben.
  void bind(const NtfyConfig& config);

  static const char* getFilePath() { return "/.crosspoint/ntfy-messages.json"; }
  void toJson(JsonDocument& doc) const;
  bool fromJson(JsonVariantConst doc);
};

#define NTFY_CONFIG NtfyConfig::getInstance()
#define NTFY_INBOX NtfyInbox::getInstance()
