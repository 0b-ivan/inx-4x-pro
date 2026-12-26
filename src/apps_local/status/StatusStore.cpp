#include "StatusStore.h"

void StatusConfig::toJson(JsonDocument& doc) const { doc["targets"] = svcstatus::formatTargets(targets); }

bool StatusConfig::fromJson(JsonVariantConst doc) {
  // Als Text gespeichert: so bleibt die Datei von Hand zu schreiben und wird
  // genauso geprüft wie die Eingabe im Browser.
  targets = svcstatus::parseTargets(doc["targets"] | "");
  return true;
}
