#include "ShakesDevice.h"

#include <cstdio>
#include <cstring>

#include "../ui/LocalI18n.h"
#include "ShakesCore.h"
#include "ShakesWriter.h"

namespace shakes {

bool Stand::usable() const {
  if (length == 0 || length >= kStandCap) return false;
  const Json all = root();
  return all.isObject() && all["figur"].isObject() && all["zeit"].number() > 0;
}

bool buildDeviceUrl(const char* server, char* out, const size_t cap) {
  if (server == nullptr || server[0] == '\0') return false;
  size_t length = strlen(server);
  if (length > 4 && strcmp(server + length - 4, "/api") == 0) length -= 4;
  const int written = snprintf(out, cap, "%.*s/geraet/api.php", static_cast<int>(length), server);
  return written > 0 && static_cast<size_t>(written) < cap;
}

bool readPairing(const char* json, const size_t length, Pairing& out) {
  const Json all = Json::parse(json, length);
  char code[16], key[kKeyLen + 2];
  all["code"].text(code, sizeof(code));
  all["schluessel"].text(key, sizeof(key));
  if (strlen(code) != kCodeLen || strlen(key) != kKeyLen) return false;
  // Der Schlüssel landet in einer Kopfzeile und in der Konfiguration.
  if (strspn(key, "0123456789abcdef") != kKeyLen) return false;
  memcpy(out.code, code, kCodeLen + 1);
  memcpy(out.key, key, kKeyLen + 1);
  return true;
}

}  // namespace shakes

namespace shakesui {
namespace {

using shakes::Json;
using toybox::localize;

// Angesammelte Produktion seit `seit`, gedeckelt auf `max` (0 ohne Grenze).
int64_t produced(const Json& source, const int64_t now) {
  const int64_t since = source["seit"].number();
  if (since <= 0 || now <= since) return 0;
  const auto amount = static_cast<int64_t>(static_cast<double>(now - since) * source["pro_stunde"].real() / 3600.0);
  const int64_t max = source["max"].number();
  return max > 0 && amount > max ? max : amount;
}

// Zeile nur, wenn etwas läuft oder lief.
void running(Writer& w, const char* label, const int64_t end, const int64_t now, const char* done) {
  if (end > 0) w.timer(label, end, now, done);
}

void tavernRows(Writer& w, const Json& tavern, const int64_t now) {
  char status[16];
  tavern["status"].text(status, sizeof(status));
  const int64_t end = tavern["bis"].number();
  if (strcmp(status, "frei") == 0) {
    w.text(localize("Character"), localize("free"));
  } else {
    const char* label = strcmp(status, "abenteuer") == 0 ? localize("On a quest")
                        : strcmp(status, "wache") == 0   ? localize("City guard")
                                                         : localize("Character");
    w.timer(label, end, now, localize("done, collect it"));
  }
}

void lustRows(Writer& w, const Json& tavern) {
  char text[32];
  snprintf(text, sizeof(text), "%lld min", static_cast<long long>(tavern["lust"].number()));
  w.text(localize("Thirst for adventure"), text);
  snprintf(text, sizeof(text), "%lld / %d", static_cast<long long>(tavern["bier"].number()), shakes::kBeersPerDay);
  w.text(localize("Beers today"), text);
}

void nowRows(Writer& w, const Json& all, const int64_t now) {
  const Json figure = all["figur"];
  tavernRows(w, all["taverne"], now);
  if (all["neuer_tag"].truth()) w.text(localize("A new day is waiting"), "");
  w.heading(localize("Timers"));
  char lust[32];
  snprintf(lust, sizeof(lust), "%lld min", static_cast<long long>(all["taverne"]["lust"].number()));
  w.text(localize("Thirst for adventure"), lust);
  const int64_t fights = all["arena"]["frei"].number();
  if (fights > 0) {
    w.number(localize("Arena fights free"), fights);
  } else {
    w.timer(localize("Arena"), all["arena"]["bis"].number(), now, localize("ready"));
  }
  w.timer(localize("Dungeon"), all["dungeons"]["bis"].number(), now, localize("ready"));
  running(w, localize("Fortress build"), all["festung"]["bau"]["bis"].number(), now, localize("done"));
  running(w, localize("Gem search"), all["festung"]["edelstein_bis"].number(), now, localize("done"));
  w.heading(localize("Supplies"));
  w.number(localize("Gold"), figure["gold"].number());
  w.number(localize("Mushrooms"), figure["pilze"].number());
  w.number(localize("Unread mail"), all["post"]["ungelesen"].number());
  const Json ready = all["abholbereit"];
  if (ready.at(0).exists()) {
    w.heading(localize("Ready to collect"));
    for (int i = 0; ready.at(i).exists() && i < 3; ++i) {
      char text[40];
      ready.at(i)["text"].text(text, sizeof(text));
      w.text(text, "");
    }
  }
}

void heroRows(Writer& w, const Json& figure) {
  char text[40];
  figure["name"].text(text, sizeof(text));
  w.text(localize("Character"), text);
  figure["klasse"].text(text, sizeof(text));
  w.text(localize("Class"), text);
  w.number(localize("Level"), figure["stufe"].number());
  w.of("XP", figure["ep"].number(), figure["ep_ziel"].number());
  w.number(localize("Rank"), figure["rang"].number());
  w.number(localize("Honor"), figure["ehre"].number());
  w.number(localize("Gold"), figure["gold"].number());
  w.number(localize("Mushrooms"), figure["pilze"].number());
  w.number(localize("Free backpack slots"), figure["rucksack_frei"].number());
}

void fortressRows(Writer& w, const Json& all, const int64_t now) {
  const Json fort = all["festung"];
  if (!fort.isObject()) {
    w.text(localize("No fortress yet"), "");
  } else {
    w.number(localize("Level"), fort["stufe"].number());
    w.of(localize("Wood"), fort["holz"]["lager"].number(), fort["holz"]["lager_max"].number());
    w.number(localize("Wood to collect"), produced(fort["holz"], now));
    w.of(localize("Stone"), fort["stein"]["lager"].number(), fort["stein"]["lager_max"].number());
    w.number(localize("Stone to collect"), produced(fort["stein"], now));
    w.number(localize("Academy XP"), produced(fort["akademie"], now));
    running(w, localize("Fortress build"), fort["bau"]["bis"].number(), now, localize("done"));
    const Json units = fort["einheiten"];
    w.number(localize("Soldiers"), units["soldaten"]["anzahl"].number());
    w.number(localize("Archers"), units["schuetzen"]["anzahl"].number());
    w.number(localize("Mages"), units["magier"]["anzahl"].number());
  }
  const Json under = all["unterwelt"];
  if (!under.isObject()) return;
  w.heading(localize("Underworld"));
  w.number(localize("Level"), under["stufe"].number());
  w.of(localize("Souls"), under["seelen"]["lager"].number(), under["seelen"]["lager_max"].number());
  w.number(localize("Souls to collect"), produced(under["seelen"], now));
  w.number(localize("Gold to collect"), produced(under["gold"], now));
  w.of(localize("Lured"), under["gelockt"].number(), under["gelockt_max"].number());
  running(w, localize("Building"), under["bau"]["bis"].number(), now, localize("done"));
}

void moreRows(Writer& w, const Json& all, const int64_t now) {
  char text[40];
  const Json guild = all["gilde"];
  if (guild.isObject()) {
    guild["name"].text(text, sizeof(text));
    w.text(localize("Guild"), text);
    w.number(localize("Rank"), guild["platz"].number());
    for (int i = 0; guild["kaempfe"].at(i).exists() && i < 2; ++i) {
      const Json fight = guild["kaempfe"].at(i);
      char kind[16];
      fight["art"].text(kind, sizeof(kind));
      fight["gegner"].text(text, sizeof(text));
      // Der Gegner bekommt eine eigene Zeile, neben der Restzeit ist kein Platz.
      if (text[0] != '\0') w.text(text, "");
      w.timer(localize(strcmp(kind, "dungeon") == 0   ? "Guild dungeon"
                       : strcmp(kind, "angriff") == 0 ? "Attack"
                                                      : "Defense"),
              fight["um"].number(), now, localize("done"));
    }
  }
  const Json daily = all["taeglich"];
  if (daily.isObject()) {
    w.heading(localize("Today"));
    const Json task = daily["aufgabe"];
    if (task.isObject()) {
      task["text"].text(text, sizeof(text));
      w.text(text, "");
      w.of(localize("Progress"), task["stand"].number(), task["ziel"].number());
    }
    w.number(localize("Dice games left"), daily["wuerfel"].number());
  }
  const Json pets = all["haustiere"];
  if (pets.isObject()) w.number(localize("Pets"), pets["anzahl"].number());
  const Json lift = all["events"]["hellevator"];
  if (lift["dabei"].truth()) w.of(localize("Hellevator cards"), lift["karten"].number(), lift["karten_max"].number());
  const Json manager = all["arena_manager"];
  if (manager.isObject()) {
    w.number(localize("Arena manager money"), manager["geld"].number());
    w.timer(localize("Arena manager"), manager["alle_fertig"].number(), now, localize("done, collect it"));
  }
  for (int i = 0; all["events"]["heute"].at(i).exists() && i < 2; ++i) {
    all["events"]["heute"].at(i).text(text, sizeof(text));
    w.text(localize("Event"), text);
  }
}

}  // namespace

void buildDevicePage(const shakes::Stand& stand, const Page page, const int64_t now, PageData& out) {
  out.count = 0;
  Writer w{out};
  const Json all = stand.root();
  switch (page) {
    case Page::Now:
      nowRows(w, all, now);
      break;
    case Page::Hero:
      heroRows(w, all["figur"]);
      break;
    case Page::Tavern:
      tavernRows(w, all["taverne"], now);
      lustRows(w, all["taverne"]);
      w.text(localize("Quests need a login"), "");
      break;
    case Page::Gear:
      w.text(localize("Items need a login"), "");
      break;
    case Page::Fortress:
      fortressRows(w, all, now);
      break;
    case Page::More:
      moreRows(w, all, now);
      if (out.count == 0) w.text(localize("Nothing to report"), "");
      break;
  }
}

}  // namespace shakesui
