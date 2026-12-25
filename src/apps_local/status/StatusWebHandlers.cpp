#include "StatusWebHandlers.h"

#include <ArduinoJson.h>
#include <WebServer.h>

#include <utility>

#include "StatusStore.h"

namespace {

void sendConfig(WebServer& server) {
  JsonDocument doc;
  doc["targets"] = svcstatus::formatTargets(STATUS_CONFIG.targets);
  String body;
  serializeJson(doc, body);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", body);
}

void save(WebServer& server) {
  JsonDocument doc;
  const String body = server.arg("plain");
  if (body.length() > 8192 || deserializeJson(doc, body) || !doc["targets"].is<const char*>()) {
    server.send(400, "text/plain", "Expected targets as text");
    return;
  }
  size_t rejected = 0;
  auto targets = svcstatus::parseTargets(doc["targets"].as<const char*>(), &rejected);
  // Lieber nichts speichern als still Zeilen verlieren.
  if (rejected > 0) {
    server.send(400, "text/plain", "Use one \"Name = http(s)://address\" per line, at most 16, without credentials");
    return;
  }
  STATUS_CONFIG.targets = std::move(targets);
  const bool saved = STATUS_CONFIG.saveToFile();
  server.send(saved ? 200 : 500, "text/plain", saved ? "Saved" : "Could not save to SD card");
}

}  // namespace

void registerStatusWebRoutes(WebServer& server) {
  STATUS_CONFIG.loadFromFile();
  server.on("/api/status-targets", HTTP_GET, [&server] { sendConfig(server); });
  server.on("/api/status-targets", HTTP_POST, [&server] { save(server); });
}
