#pragma once

// Die Endpunkte der Status-App auf der SD-Karte.

#include <ArduinoJson.h>
#include <PersistableStore.h>

#include <vector>

#include "StatusCore.h"

class StatusConfig : public PersistableStore<StatusConfig> {
  friend class PersistableStore<StatusConfig>;

 public:
  std::vector<svcstatus::Target> targets;

  static const char* getFilePath() { return "/.crosspoint/status.json"; }
  void toJson(JsonDocument& doc) const;
  bool fromJson(JsonVariantConst doc);
};

#define STATUS_CONFIG StatusConfig::getInstance()
