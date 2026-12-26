#include "NtfyWebHandlers.h"

#include <ArduinoJson.h>
#include <WebServer.h>

#include "NtfyStore.h"
#include "NtfySync.h"

namespace {

void sendConfig(WebServer& server) {
  JsonDocument doc;
  doc["server"] = NTFY_CONFIG.server;
  doc["topics"] = NTFY_CONFIG.topics;
  doc["hasToken"] = !NTFY_CONFIG.token.empty();
  String body;
  serializeJson(doc, body);
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", body);
}

void saveOrTest(WebServer& server, const bool testOnly) {
  JsonDocument doc;
  const String body = server.arg("plain");
  if (body.length() > 2048 || deserializeJson(doc, body) || !doc["server"].is<const char*>() ||
      !doc["topics"].is<const char*>()) {
    server.send(400, "text/plain", "Server und Topics werden als Text erwartet");
    return;
  }
  const std::string address = ntfy::normalizeServer(doc["server"].as<const char*>());
  if (address.empty()) {
    server.send(400, "text/plain", "Bitte eine HTTP(S)-Serveradresse ohne Zugangsdaten eintragen");
    return;
  }
  const std::string topics = ntfy::normalizeTopics(doc["topics"].as<const char*>());
  if (topics.empty()) {
    server.send(400, "text/plain", "Bitte 1 bis 8 Topics eintragen (Buchstaben, Ziffern, - und _), durch Komma getrennt");
    return;
  }
  // Ohne "token" bleibt der gespeicherte, aber nur für denselben Server.
  std::string token = address == NTFY_CONFIG.server ? NTFY_CONFIG.token : std::string();
  if (doc["token"].is<const char*>()) token = doc["token"].as<const char*>();
  if (token.size() > 128) {
    server.send(400, "text/plain", "Das Token ist zu lang");
    return;
  }

  if (testOnly) {
    const auto result = ntfy::fetch(address, topics, token, "latest");
    if (result.ok) {
      server.send(200, "text/plain", "Verbindung in Ordnung");
    } else {
      String error = "Abruf fehlgeschlagen (HTTP ";
      error += String(result.status);
      error += "). 401/403: Token prüfen. 0: Adresse, WLAN, DNS und TLS prüfen.";
      server.send(422, "text/plain", error);
    }
    return;
  }

  NTFY_CONFIG.server = address;
  NTFY_CONFIG.topics = topics;
  NTFY_CONFIG.token = token;
  const bool saved = NTFY_CONFIG.saveToFile();
  server.send(saved ? 200 : 500, "text/plain", saved ? "Gespeichert" : "Speichern auf der SD-Karte fehlgeschlagen");
}

}  // namespace

void registerNtfyWebRoutes(WebServer& server) {
  NTFY_CONFIG.loadFromFile();
  server.on("/api/ntfy", HTTP_GET, [&server] { sendConfig(server); });
  server.on("/api/ntfy", HTTP_POST, [&server] { saveOrTest(server, false); });
  server.on("/api/ntfy/test", HTTP_POST, [&server] { saveOrTest(server, true); });
}
