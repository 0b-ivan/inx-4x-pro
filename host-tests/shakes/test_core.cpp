#include <cstdio>
#include <cstring>
#include <memory>
#include <string>

#include "../../src/apps_local/shakes/ShakesCore.h"
#include "../../src/apps_local/shakes/ShakesDevice.h"
#include "../../src/apps_local/shakes/ShakesFight.h"
#include "../../src/apps_local/shakes/ShakesGear.h"
#include "../../src/apps_local/shakes/ShakesPages.h"

namespace {

int checks = 0;
int failed = 0;

void expect(const bool ok, const char* what) {
  ++checks;
  if (!ok) {
    ++failed;
    std::printf("FAIL shakes  %s\n", what);
  }
}

bool sha1Is(const std::string& input, const char* want) {
  char got[41];
  shakes::sha1Hex(input.data(), input.size(), got);
  return std::strcmp(got, want) == 0;
}

// Ein Spielstand, in dem jeder Wert seine eigene Nummer ist, bis auf die hier
// gesetzten.
std::string save() {
  std::string out;
  for (int i = 0; i < 758; ++i) {
    long long value = i;
    if (i == 2) value = 1800000000;
    if (i == 7) value = 12 + 3 * 65536;
    if (i == 13) value = 123456789012LL;
    if (i == 27) value = 2 + 50 * 65536;
    if (i == 29) value = 9 + 100 * 65536;
    if (i == 45) value = 2;
    if (i == 47) value = 1800000600;
    if (i == 235) value = -7;
    out += std::to_string(value);
    out += '/';
  }
  return out;
}

shakes::Outcome parse(shakes::ResponseParser& parser, const std::string& text, const size_t step) {
  for (size_t i = 0; i < text.size(); i += step) {
    parser.feed(text.data() + i, std::min(step, text.size() - i));
  }
  return parser.finish();
}

}  // namespace

int main() {
  expect(sha1Is("", "da39a3ee5e6b4b0d3255bfef95601890afd80709"), "sha1 leer");
  expect(sha1Is("abc", "a9993e364706816aba3e25717850c26c9cd0d89d"), "sha1 abc");
  // 56 Zeichen: die Länge passt nicht mehr in denselben Block.
  expect(sha1Is("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", "84983e441c3bd26ebaae4aa1f95129e5e54670f1"),
         "sha1 zwei Blöcke");

  // FIPS 197, Anhang B.
  const uint8_t key[16] = {0x2b, 0x7e, 0x15, 0x16, 0x28, 0xae, 0xd2, 0xa6,
                           0xab, 0xf7, 0x15, 0x88, 0x09, 0xcf, 0x4f, 0x3c};
  const uint8_t in[16] = {0x32, 0x43, 0xf6, 0xa8, 0x88, 0x5a, 0x30, 0x8d,
                          0x31, 0x31, 0x98, 0xa2, 0xe0, 0x37, 0x07, 0x34};
  const uint8_t want[16] = {0x39, 0x25, 0x84, 0x1d, 0x02, 0xdc, 0x09, 0xfb,
                            0xdc, 0x11, 0x85, 0x97, 0x19, 0x6a, 0x0b, 0x32};
  uint8_t out[16];
  shakes::aes128EncryptBlock(key, in, out);
  expect(std::memcmp(out, want, 16) == 0, "AES-128");

  // Vergleichswerte aus Pythons hashlib und cryptography.
  char url[shakes::kUrlCap];
  expect(shakes::buildLoginUrl("https://h/api", "Held", "0123456789", "abc123", url, sizeof(url)), "Anmelde-URL");
  expect(
      std::strcmp(url,
                  "https://h/api/req.php?req=0-00000000000000"
                  "iY0Ap3B2omAw8Cx-hkM-uVt5DjJgRqZHqWLBMPNmGmXQpqhmDvWqgLXGopjg5a4rPD62zSPBk2Rzxn_keMwdHyosoJGHw9k7RI"
                  "BhLdCYtO10m842JlPw3yUE4NidpKrbZqd-5DFTfzpLv-b2JccTgg") == 0,
      "Anmelde-URL stimmt mit der Referenz überein");
  expect(shakes::buildPollUrl("https://h/api", "0123456789abcdef0123456789abcdef", url, sizeof(url)), "Abruf-URL");
  expect(std::strcmp(url,
                     "https://h/api/req.php?req=0-00000000000000"
                     "JzFkZgipeKwpazwmWuSK5hSgRRTao8qLK32fHmQUzySWuYLgLB54oT47oulsFIUq") == 0,
         "Abruf-URL stimmt mit der Referenz überein");

  expect(!shakes::buildLoginUrl("https://h", "a/b", "x", "n", url, sizeof(url)), "Trenner im Namen abgelehnt");
  expect(!shakes::buildLoginUrl("https://h", "a", "", "n", url, sizeof(url)), "leeres Passwort abgelehnt");
  expect(!shakes::buildPollUrl("https://h", "kurz", url, sizeof(url)), "falsche Sitzung abgelehnt");
  const std::string longName(shakes::kNameCap - 1, 'n');
  const std::string longServer = "https://" + std::string(shakes::kServerCap - 9, 's');
  const std::string longPassword(shakes::kPasswordCap - 1, 'p');
  expect(shakes::buildLoginUrl(longServer.c_str(), longName.c_str(), longPassword.c_str(), "0123456789abcdef", url,
                               sizeof(url)),
         "größte Angaben passen");

  char server[shakes::kServerCap];
  expect(shakes::normalizeServer(" spiel.example/api/ ", server, sizeof(server)) &&
             std::strcmp(server, "https://spiel.example/api") == 0,
         "https ergänzt");
  expect(shakes::normalizeServer("http://10.0.0.2:8088/req.php", server, sizeof(server)) &&
             std::strcmp(server, "http://10.0.0.2:8088") == 0,
         "req.php entfernt");
  expect(!shakes::normalizeServer("", server, sizeof(server)), "leere Adresse");
  expect(!shakes::normalizeServer("ftp://x", server, sizeof(server)), "fremdes Schema");
  expect(!shakes::normalizeServer("a b", server, sizeof(server)), "Leerzeichen");
  expect(!shakes::normalizeServer("https://", server, sizeof(server)), "nur Schema");

  const std::string session = "0123456789abcdef0123456789abcdef";
  const std::string login = "sfgame:1&act:accountlogin&login count:5&sessionid:" + session +
                            "&ownplayersave.playerSave:" + save() + "&owndescription.s:a:b&ownplayername.r:Held\n";
  for (const size_t step : {size_t{1}, size_t{7}, login.size()}) {
    shakes::Save s;
    shakes::ResponseParser parser(s);
    expect(parse(parser, login, step) == shakes::Outcome::Ok, "Anmeldung gelesen");
    expect(std::strcmp(parser.session(), session.c_str()) == 0, "Sitzung");
    expect(std::strcmp(parser.name(), "Held") == 0, "Name ohne Zeilenende");
    expect(s.count == 758, "alle Werte");
    expect(s.low(7) == 12 && s.low(27) == 2 && s.low(29) == 9 && s.high(27) == 50, "16-Bit-Hälften");
    expect(s.at(13) == 123456789012LL, "Geld über 32 Bit");
    expect(s.at(235) == -7, "negative Werte");
    expect(s.at(-1) == 0 && s.at(758) == 0, "außerhalb");
  }

  {
    // Ein Teilupdate darf den Spielstand nicht ersetzen.
    shakes::Save s;
    shakes::ResponseParser parser(s);
    expect(parse(parser,
                 "sfgame:1&ownplayersave.playerSave:" + save() +
                     "&#ownplayersave.playerSave:434/9&owngroupname.r:Nachtwache&Success:",
                 3) == shakes::Outcome::Ok,
           "Abruf gelesen");
    expect(s.low(7) == 12, "Teilupdate übergangen");
    expect(std::strcmp(parser.guild(), "Nachtwache") == 0, "Gilde");
  }

  {
    shakes::Snapshot snapshot;
    shakes::Save& s = snapshot.save;
    shakes::ResponseParser parser(s);
    parse(parser, login, 64);
    snapshot.size = sizeof(snapshot);
    expect(shakes::usableSnapshot(snapshot, sizeof(snapshot)), "gespeicherter Stand");
    expect(!shakes::usableSnapshot(snapshot, sizeof(snapshot) - 1), "abgeschnittene Datei");
    snapshot.magic = 0;
    expect(!shakes::usableSnapshot(snapshot, sizeof(snapshot)), "fremde Datei");

    // Jede Seite hat Zeilen und bleibt in ihrer Grenze, auch wenn alles belegt ist.
    for (int i = 0; i < shakesui::kPages; ++i) {
      shakesui::PageData page;
      shakesui::buildPage(snapshot, static_cast<shakesui::Page>(i), s.at(2), page);
      expect(page.count > 0 && page.count <= shakesui::kMaxLines, shakesui::pageTitle(static_cast<shakesui::Page>(i)));
    }
    shakesui::PageData page;
    shakesui::buildPage(snapshot, shakesui::Page::Now, s.at(2), page);
    expect(std::strcmp(page.lines[0].label, "On a quest") == 0 && std::strcmp(page.lines[0].value, "10 min") == 0,
           "Status mit Restzeit");
  }

  const struct {
    const char* text;
    shakes::Outcome outcome;
  } failures[] = {
      {"&Error:sessionid invalid", shakes::Outcome::SessionExpired},
      {"Error:sessionid invalid", shakes::Outcome::SessionExpired},
      {"sfgame:1&Error:wrong pass", shakes::Outcome::WrongPassword},
      {"&Error:player not found", shakes::Outcome::UnknownPlayer},
      {"&Error:Der Server wird gewartet.", shakes::Outcome::ServerError},
      {"<!doctype html><title>Anmelden</title>", shakes::Outcome::BadResponse},
      {"sfgame:1&ownplayersave.playerSave:1/2/3", shakes::Outcome::BadResponse},
      {"", shakes::Outcome::BadResponse},
  };
  for (const auto& failure : failures) {
    shakes::Save s;
    shakes::ResponseParser parser(s);
    expect(parse(parser, failure.text, 5) == failure.outcome, failure.text);
  }

  {
    const char* session = "0123456789abcdef0123456789abcdef";
    expect(shakes::buildStartUrl("https://h", session, 2, false, url, sizeof(url)), "Annehmen-URL");
    expect(shakes::buildFinishUrl("https://h", session, url, sizeof(url)), "Abholen-URL");
    expect(!shakes::buildStartUrl("https://h", session, 0, false, url, sizeof(url)), "Auftrag 0 abgelehnt");
    expect(!shakes::buildStartUrl("https://h", session, 4, false, url, sizeof(url)), "Auftrag 4 abgelehnt");

    shakes::Save a;
    a.v[2] = 1000;
    a.v[45] = 2;
    a.v[46] = 1;
    a.v[47] = 1001;
    expect(!shakes::questDone(a), "läuft noch: nicht abholen");
    a.v[47] = 1000;
    expect(shakes::questDone(a), "fertig");
    a.v[45] = 1;
    expect(!shakes::questDone(a), "Stadtwache ist kein Auftrag");

    shakes::Save b = a;
    expect(shakes::sameQuest(a, b, 2), "gleiches Angebot");
    b.v[281] = 5;
    expect(!shakes::sameQuest(a, b, 2) && shakes::sameQuest(a, b, 1), "geändertes Angebot");

    shakes::Save s;
    shakes::ResponseParser parser(s);
    expect(parse(parser, "&Error:your backpack is full", 4) == shakes::Outcome::BackpackFull, "Rucksack voll");
    shakes::Save s2;
    shakes::ResponseParser tired(s2);
    expect(parse(tired, "&Error:need more adventurelust", 4) == shakes::Outcome::TooTired, "zu müde");
    shakes::Save s3;
    shakes::ResponseParser fight(s3);
    expect(parse(fight, "fight.r:1,2:3&winnerid:4711&Success:&ownplayersave.playerSave:" + save(), 3) ==
                   shakes::Outcome::Ok &&
               fight.winner() == 4711,
           "Kampfsieger");

    expect(shakes::buildBeerUrl("https://h", session, url, sizeof(url)), "Bier-URL");
    shakes::Save thirsty;
    thirsty.v[456] = shakes::kBeerThirstLimit;
    thirsty.v[457] = 10;
    expect(shakes::beerPossible(thirsty), "Bier an der Grenze");
    thirsty.v[456] += 1;
    expect(!shakes::beerPossible(thirsty), "noch zu munter");
    thirsty.v[456] = 0;
    thirsty.v[457] = shakes::kBeersPerDay;
    expect(!shakes::beerPossible(thirsty), "Tageslimit");

    const struct {
      const char* answer;
      shakes::Outcome outcome;
    } errors[] = {{"&Error:cannot afford beer", shakes::Outcome::NoMushrooms},
                  {"&Error:2muchthirst", shakes::Outcome::NotThirsty},
                  {"&Error:max beers", shakes::Outcome::MaxBeers},
                  {"&Error:no quest atm", shakes::Outcome::NoQuest}};
    for (const auto& error : errors) {
      shakes::Save save4;
      shakes::ResponseParser answer(save4);
      expect(parse(answer, error.answer, 5) == error.outcome, error.answer);
    }
  }

  {  // Lesezugang
    char url[160];
    expect(
        shakes::buildDeviceUrl("https://h/api", url, sizeof(url)) && std::strcmp(url, "https://h/geraet/api.php") == 0,
        "Adresse mit /api");
    expect(shakes::buildDeviceUrl("https://h", url, sizeof(url)) && std::strcmp(url, "https://h/geraet/api.php") == 0,
           "Adresse ohne /api");
    expect(!shakes::buildDeviceUrl("", url, sizeof(url)), "keine Adresse");

    const char* nested = "{\"a\":{\"b\":\"}\\\"{\",\"c\":[1,{\"d\":-2}]},\"e\":12.5,\"f\":true,\"g\":null}";
    const auto all = shakes::Json::parse(nested, std::strlen(nested));
    expect(all["a"]["c"].at(1)["d"].number() == -2, "verschachtelt, Klammern im Text");
    expect(all["e"].real() > 12.4 && all["f"].truth() && !all["g"].isObject(), "Zahl, Wahrheit, null");
    expect(!all["x"].exists() && !all["a"]["c"].at(2).exists() && all["g"]["y"].number() == 0, "Fehlendes bleibt leer");
    char cut[4];
    const char* umlaut = "{\"n\":\"ab\xc3\xa4\"}";
    shakes::Json::parse(umlaut, std::strlen(umlaut))["n"].text(cut, sizeof(cut));
    expect(std::strcmp(cut, "ab") == 0, "kein halber Umlaut");
    expect(!shakes::Json::parse("{\"a\":{\"b\":1", 11).exists(), "abgeschnitten");

    const std::string key(64, 'a');
    const std::string answer = "{\"code\":\"AB2CD3\",\"schluessel\":\"" + key + "\",\"gueltig_bis\":9}";
    shakes::Pairing pairing;
    expect(shakes::readPairing(answer.data(), answer.size(), pairing) && key == pairing.key, "Kopplung");
    const std::string bad = "{\"code\":\"AB2CD3\",\"schluessel\":\"" + std::string(63, 'a') + "\\n\"}";
    expect(!shakes::readPairing(bad.data(), bad.size(), pairing), "Schlüssel mit Zeilenumbruch abgelehnt");

    static shakes::Stand stand;
    const char* json =
        "{\"v\":1,\"zeit\":1000,\"figur\":{\"name\":\"Ivan\",\"gold\":5},\"taverne\":{\"status\":\"abenteuer\",\"bis\":"
        "1300},"
        "\"festung\":{\"holz\":{\"lager\":1,\"lager_max\":9,\"seit\":400,\"pro_stunde\":600,\"max\":50}},"
        "\"unterwelt\":null}";
    stand.length = std::strlen(json);
    std::memcpy(stand.json, json, stand.length);
    expect(stand.usable(), "Stand lesbar");
    static shakesui::PageData page;
    shakesui::buildDevicePage(stand, shakesui::Page::Fortress, 1000, page);
    bool capped = false;
    for (int i = 0; i < page.count; ++i) capped |= std::strcmp(page.lines[i].value, "50") == 0;
    expect(capped, "Produktion gedeckelt");
    for (int i = 0; i < shakesui::kPages; ++i) {
      shakesui::buildDevicePage(stand, static_cast<shakesui::Page>(i), 2000, page);
      expect(page.count > 0 && page.count <= shakesui::kMaxLines, "jede Seite hat Zeilen");
    }
    stand.length = 10;
    expect(!stand.usable(), "halbe Antwort verworfen");
  }

  char text[32];
  shakes::formatDuration(1, text, sizeof(text));
  expect(std::strcmp(text, "1 min") == 0, "aufgerundet");
  shakes::formatDuration(2 * 3600 + 300, text, sizeof(text));
  expect(std::strcmp(text, "2 h 05 min") == 0, "Stunden");
  shakes::formatNumber(1234567, text, sizeof(text));
  expect(std::strcmp(text, "1.234.567") == 0, "Tausenderpunkte");
  shakes::formatNumber(-5, text, sizeof(text));
  expect(std::strcmp(text, "-5") == 0, "negativ");
  expect(shakes::secondsLeft(5, 10) == 0, "nie negativ");

  {  // Items über den Gerätezugang
    auto gear = std::make_unique<shakes::Stand>();
    const char* json =
        R"({"v":1,"bereich":"ausruestung","darf_ausruesten":true,)"
        R"("ausruestung":{"plaetze":10,"items":[{"id":5,"platz":1,"art":"helm","name":"Alter Helm","tragbar":true,"ruestung":9}]},)"
        R"("rucksack":{"plaetze":5,"items":[{"id":7,"platz":2,"art":"helm","name":"Neuer Helm","tragbar":true},)"
        R"({"id":8,"platz":3,"art":"trank","name":"Trank","tragbar":false},)"
        R"({"id":9,"platz":4,"art":"waffe","name":"Stab","tragbar":false}]}})";
    gear->length = std::strlen(json);
    std::memcpy(gear->json, json, gear->length + 1);
    expect(shakes::usableGear(*gear), "Liste lesbar");
    expect(shakes::gearItem(*gear, 1)["id"].number() == 5 && shakes::gearItem(*gear, 12)["id"].number() == 7, "Plätze");
    expect(!shakes::gearItem(*gear, 11).exists() && !shakes::gearItem(*gear, 0).exists(), "leeres Fach");
    expect(shakes::wornSlot(shakes::gearItem(*gear, 12)) == 1 && shakes::wornSlot(shakes::gearItem(*gear, 13)) == 0,
           "Art zu Platz");
    shakes::Move move;
    char body[96];
    expect(shakes::planMove(*gear, 12, move) && move.wear && move.expected == 5, "Anlegen geplant");
    expect(shakes::buildMoveBody(move, body, sizeof(body)) && std::strcmp(body, "item=7&ziel=ausruestung&dort=5") == 0,
           "Anlegen-Felder");
    expect(!shakes::moveArrived(*gear, move), "noch nicht angelegt");
    expect(shakes::planMove(*gear, 1, move) && !move.wear, "Ablegen geplant");
    expect(shakes::buildMoveBody(move, body, sizeof(body)) && std::strcmp(body, "item=5&ziel=rucksack&dort=0") == 0,
           "Ablegen-Felder");
    expect(!shakes::planMove(*gear, 13, move), "Trank nicht");
    expect(!shakes::planMove(*gear, 14, move), "falsche Klasse nicht");
    char url[shakes::kUrlCap];
    expect(shakes::buildGearUrl("https://h/api", true, url, sizeof(url)) &&
               std::strcmp(url, "https://h/geraet/api.php?aktion=ausruesten") == 0,
           "Zug-Adresse");
    expect(shakesui::moveError(403, "nicht_erlaubt") != nullptr && shakesui::moveError(418, "") == nullptr, "Absagen");
    char* flag = std::strstr(gear->json, "true");
    std::memcpy(flag, "null", 4);
    expect(!shakes::planMove(*gear, 12, move), "gesperrtes Gerät plant nichts");
  }

  {  // Kampf-Wiedergabe
    const char* json =
        R"({"gewonnen":true,"ich":1,"runden":[{"kaempfer":[{"name":"Ork","stufe":3,"leben":100,"leben_max":100},)"
        R"({"name":"Ivo","stufe":5,"leben":200,"leben_max":200}],)"
        R"("schlaege":[[1,1,40],[0,0,150],[1,4,40],[0,100,100],[1,200,100],[1,11,-5]]}]})";
    const shakes::Json fight = shakes::Json::parse(json, std::strlen(json));
    expect(shakes::fightSteps(fight) == 7, "Schritte");
    shakes::Frame frame;
    shakes::fightFrame(fight, 0, frame);
    expect(std::strcmp(frame.fighters[0].name, "Ivo") == 0 && frame.lines == 0 && !frame.done, "eigene Seite zuerst");
    shakes::fightFrame(fight, 1, frame);
    expect(frame.fighters[1].life == 40 && std::strstr(frame.log[0], "60") != nullptr, "Schaden trifft den Gegner");
    shakes::fightFrame(fight, 4, frame);
    expect(frame.fighters[1].life == 100 && frame.fighters[0].life == 150, "Wiederbelebung gilt der Seite selbst");
    shakes::fightFrame(fight, 6, frame);
    expect(frame.done && frame.won && frame.fighters[1].life == 0 && frame.lines == 6, "Ende, Leben nie negativ");
    expect(shakes::fightSteps(shakes::Json::parse("{}", 2)) == 0, "kein Kampf");
    const char* json2 = R"({"monster_bereiche":{"troll":[[20,23]],"assassine":[[93,95]]}})";
    const shakes::Json table = shakes::Json::parse(json2, std::strlen(json2));
    shakes::Fighter who;
    who.monster = 21;
    expect(std::strcmp(shakes::figureFor(who, table), "troll") == 0 && shakes::facesLeft("troll"), "Monsterbild");
    who.monster = 94;
    expect(std::strcmp(shakes::figureFor(who, table), "assassine") == 0, "Klassenbild für Menschen");
    who.monster = 5;
    expect(std::strcmp(shakes::figureFor(who, table), "unbekannt") == 0, "unbekanntes Monster");
    who.monster = 392;
    expect(std::strcmp(shakes::figureFor(who, table), "magier") == 0, "Gefährte");
    who.player = true;
    who.klasse = 3;
    expect(std::strcmp(shakes::figureFor(who, table), "kundschafter") == 0 && !shakes::facesLeft("kundschafter"),
           "Spieler nach Klasse");
    char url[shakes::kUrlCap];
    expect(shakes::buildFightsUrl("https://h", 123, url, sizeof(url)) &&
               std::strcmp(url, "https://h/geraet/api.php?bereich=kampf&id=123") == 0,
           "Kampf-Adresse");
  }

  std::printf("shakes: %d checks, %d failed\n", checks, failed);
  return failed == 0 ? 0 : 1;
}
