#include "ShakesActivity.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <ObfuscationUtils.h>
#include <WiFi.h>
#include <esp_random.h>

#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>

#include "../../SilentRestart.h"
#include "../../activities/network/WifiSelectionActivity.h"
#include "../../activities/util/KeyboardEntryActivity.h"
#include "../../network/HttpDownloader.h"
#include "../Shelf.h"
#include "../ui/LocalI18n.h"
#include "../ui/Toybox.h"
#include "../ui/ToyboxTheme.h"
#include "DevMode.h"
#include "ShakesSprite.h"
#include "ShakesWriter.h"

namespace fui = freeink::ui;

namespace {

// Kennwort verschleiert mit dem Geräteschlüssel, wie die anderen Zugänge.
constexpr const char* kConfigPath = "/.crosspoint/shakes.cfg";
constexpr size_t kConfigCap = 768;
// Der letzte Spielstand, damit er auch ohne Netz lesbar ist.
constexpr const char* kSnapshotPath = "/.crosspoint/shakes.dat";
// Die letzte Antwort des Lesezugangs: eine Zeile Uhrzeit, dann JSON.
constexpr const char* kStandPath = "/.crosspoint/shakes.json";
constexpr const char* kGearPath = "/.crosspoint/shakes.items.json";
// Davor liegende Uhrzeiten heißen: die Geräteuhr wurde nie gestellt.
constexpr int64_t kClockFloor = 1700000000;

int64_t deviceClock() {
  const auto now = static_cast<int64_t>(std::time(nullptr));
  return now > kClockFloor ? now : 0;
}

// Schreibt den Rest der Zeile nach "key=" in out; zu lange Werte bleiben leer.
void readValue(const char* config, const char* key, char* out, const size_t cap) {
  out[0] = '\0';
  const size_t keyLength = strlen(key);
  for (const char* line = config; line != nullptr && *line != '\0';) {
    const size_t length = strcspn(line, "\n");
    if (length > keyLength && strncmp(line, key, keyLength) == 0 && line[keyLength] == '=') {
      const size_t valueLength = length - keyLength - 1;
      if (valueLength < cap) {
        memcpy(out, line + keyLength + 1, valueLength);
        out[valueLength] = '\0';
      }
      return;
    }
    line += length;
    if (*line == '\n') ++line;
  }
}

}  // namespace

std::unique_ptr<Activity> ShakesActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<ShakesActivity>(renderer, mappedInput);
}

void ShakesActivity::onEnter() {
  Activity::onEnter();
  toybox::ensureFonts(renderer);
  snapshot_ = makeUniqueNoThrow<shakes::Snapshot>();
  page_ = makeUniqueNoThrow<shakesui::PageData>();
  stand_ = makeUniqueNoThrow<shakes::Stand>();
  gear_ = makeUniqueNoThrow<shakes::Stand>();
  if (!snapshot_ || !page_ || !stand_ || !gear_) {
    LOG_ERR("SHAKES", "OOM: snapshot");
    showNotice(toybox::localize("NO ANSWER"), toybox::localize("Out of memory."));
    requestUpdate();
    return;
  }
  loadConfig();
  loadSnapshot();
  loadStand();
  loadGear();
  view_ = code_[0] != '\0' ? View::Pair : canShow() ? View::Pages : View::Account;
  requestUpdate();
  // Mit gespeichertem Stand bleibt das Funkmodul aus, bis jemand aktualisiert.
  if (!canShow() && code_[0] == '\0') {
    if (paired()) {
      startRequest(Request::Stand);
    } else if (session_[0] != '\0') {
      startRequest(Request::Poll);
    }
  }
}

void ShakesActivity::onExit() {
  // Wie die anderen Netz-Apps: das Funkmodul nicht warm zurücklassen.
  if (WiFi.getMode() != WIFI_MODE_NULL && !devmode::holdsRadio()) {
    WiFi.disconnect(false);
    delay(30);
    silentRestart();
  }
  Activity::onExit();
}

void ShakesActivity::loadConfig() {
  if (!Storage.exists(kConfigPath)) return;
  auto buffer = makeUniqueNoThrow<char[]>(kConfigCap);
  if (!buffer) {
    LOG_ERR("SHAKES", "OOM: config");
    return;
  }
  memset(buffer.get(), 0, kConfigCap);
  if (Storage.readFileToBuffer(kConfigPath, buffer.get(), kConfigCap) == 0) return;
  readValue(buffer.get(), "server", server_, sizeof(server_));
  readValue(buffer.get(), "name", user_, sizeof(user_));
  readValue(buffer.get(), "session", session_, sizeof(session_));
  readValue(buffer.get(), "code", code_, sizeof(code_));
  char hiddenKey[160];
  readValue(buffer.get(), "key", hiddenKey, sizeof(hiddenKey));
  bool keyOk = false;
  const std::string key = obfuscation::deobfuscateFromBase64(hiddenKey, &keyOk);
  if (keyOk && key.size() == shakes::kKeyLen) snprintf(key_, sizeof(key_), "%s", key.c_str());
  char hidden[128];
  readValue(buffer.get(), "pass", hidden, sizeof(hidden));
  bool ok = false;
  const std::string plain = obfuscation::deobfuscateFromBase64(hidden, &ok);
  if (ok && plain.size() < sizeof(password_)) snprintf(password_, sizeof(password_), "%s", plain.c_str());
}

void ShakesActivity::saveConfig() const {
  String out = "server=";
  out += server_;
  out += "\nname=";
  out += user_;
  out += "\npass=";
  out += obfuscation::obfuscateToBase64(password_);
  out += "\nsession=";
  out += session_;
  out += "\ncode=";
  out += code_;
  out += "\nkey=";
  if (key_[0] != '\0') out += obfuscation::obfuscateToBase64(key_);
  out += "\n";
  if (!Storage.writeFile(kConfigPath, out)) LOG_ERR("SHAKES", "could not write %s", kConfigPath);
}

void ShakesActivity::loadSnapshot() {
  hasData_ = false;
  if (!Storage.exists(kSnapshotPath)) return;
  HalFile file;
  if (!Storage.openFileForRead("SHAKES", kSnapshotPath, file)) return;
  const int got = file.read(snapshot_.get(), sizeof(shakes::Snapshot));
  hasData_ = got > 0 && shakes::usableSnapshot(*snapshot_, static_cast<size_t>(got));
}

void ShakesActivity::saveSnapshot() const {
  HalFile file;
  if (!Storage.openFileForWrite("SHAKES", kSnapshotPath, file) ||
      file.write(snapshot_.get(), sizeof(shakes::Snapshot)) != sizeof(shakes::Snapshot)) {
    LOG_ERR("SHAKES", "could not write %s", kSnapshotPath);
  }
}

void ShakesActivity::forgetSnapshot() {
  hasData_ = false;
  if (Storage.exists(kSnapshotPath)) Storage.remove(kSnapshotPath);
}

bool ShakesActivity::readStored(const char* path, shakes::Stand& out) {
  if (!Storage.exists(path)) return false;
  HalFile file;
  if (!Storage.openFileForRead("SHAKES", path, file)) return false;
  int64_t when = 0;
  if (file.read(&when, sizeof(when)) != sizeof(when)) return false;
  const int got = file.read(out.json, shakes::kStandCap - 1);
  out.fetchedAt = when;
  out.length = got > 0 ? static_cast<size_t>(got) : 0;
  out.json[out.length] = '\0';
  return true;
}

void ShakesActivity::writeStored(const char* path, const shakes::Stand& stand) {
  HalFile file;
  if (!Storage.openFileForWrite("SHAKES", path, file) ||
      file.write(&stand.fetchedAt, sizeof(stand.fetchedAt)) != sizeof(stand.fetchedAt) ||
      file.write(stand.json, stand.length) != stand.length) {
    LOG_ERR("SHAKES", "could not write %s", path);
  }
}

void ShakesActivity::loadStand() { hasStand_ = paired() && readStored(kStandPath, *stand_) && stand_->usable(); }

void ShakesActivity::loadGear() { hasGear_ = paired() && readStored(kGearPath, *gear_) && shakes::usableGear(*gear_); }

void ShakesActivity::unpair() {
  key_[0] = '\0';
  code_[0] = '\0';
  hasStand_ = false;
  standThisBoot_ = false;
  if (Storage.exists(kStandPath)) Storage.remove(kStandPath);
  hasGear_ = false;
  gearThisBoot_ = false;
  if (Storage.exists(kGearPath)) Storage.remove(kGearPath);
  saveConfig();
}

void ShakesActivity::startPairing() {
  auto url = makeUniqueNoThrow<char[]>(shakes::kUrlCap);
  if (!url || !shakes::buildDeviceUrl(server_, url.get(), shakes::kUrlCap)) return;
  std::string body;
  const bool ok = HttpDownloader::fetchWithKey(
      url.get(),
      [&body](const uint8_t* data, size_t length) {
        if (body.size() + length > 512) return false;
        body.append(reinterpret_cast<const char*>(data), length);
        return true;
      },
      "", "{}");
  shakes::Pairing pairing;
  if (!ok || !shakes::readPairing(body.data(), body.size(), pairing)) {
    char why[96];
    snprintf(why, sizeof(why), toybox::localize("Pairing did not start (HTTP %d)."), HttpDownloader::lastStatus());
    showNotice(toybox::localize("NO ANSWER"), why, toybox::localize("ACCOUNT"), shakesui::ActionAccount);
    return;
  }
  unpair();
  memcpy(key_, pairing.key, sizeof(key_));
  memcpy(code_, pairing.code, sizeof(code_));
  saveConfig();
  pairPending_ = false;
  view_ = View::Pair;
}

void ShakesActivity::fetchStand(const bool quiet) {
  auto url = makeUniqueNoThrow<char[]>(shakes::kUrlCap);
  auto incoming = makeUniqueNoThrow<shakes::Stand>();
  if (!url || !incoming || !shakes::buildDeviceUrl(server_, url.get(), shakes::kUrlCap)) return;
  shakes::Stand* sink = incoming.get();
  const bool ok = HttpDownloader::fetchWithKey(
      url.get(),
      [sink](const uint8_t* data, size_t length) {
        if (sink->length + length >= shakes::kStandCap) return false;
        memcpy(sink->json + sink->length, data, length);
        sink->length += length;
        return true;
      },
      key_);
  const int status = HttpDownloader::lastStatus();
  if (ok && incoming->usable()) {
    incoming->fetchedAt = deviceClock();
    stand_ = std::move(incoming);
    code_[0] = '\0';
    saveConfig();
    writeStored(kStandPath, *stand_);
    hasStand_ = true;
    standThisBoot_ = true;
    standMillis_ = millis();
    // Die Items haben eine eigene Liste; fehlt sie, bleibt der alte Stand.
    fetchGear(true);
    if (!quiet) {
      view_ = View::Pages;
      shownMinutes_ = minuteSignature();
    }
    return;
  }
  if (quiet) return;
  const bool pairing = code_[0] != '\0';
  if (pairing && status == 403) {
    pairPending_ = true;
    view_ = View::Pair;
    return;
  }
  if (status == 401) {
    unpair();
    showNotice(toybox::localize("PAIR AGAIN"), toybox::localize("The server no longer knows this reader."),
               toybox::localize("ACCOUNT"), shakesui::ActionAccount);
    return;
  }
  char why[96];
  if (status == 503) {
    snprintf(why, sizeof(why), "%s", toybox::localize("The game is under maintenance."));
  } else {
    snprintf(why, sizeof(why), toybox::localize("The server did not answer (HTTP %d)."), status);
  }
  showNotice(toybox::localize("NO ANSWER"), why, canShow() ? "OK" : toybox::localize("ACCOUNT"),
             canShow() ? shakesui::ActionBack : shakesui::ActionAccount);
}

bool ShakesActivity::keyedRequest(const char* url, const char* body, char* out, const size_t cap, size_t& length) {
  length = 0;
  size_t* used = &length;
  return HttpDownloader::fetchWithKey(
      url,
      [out, cap, used](const uint8_t* data, size_t size) {
        if (*used + size >= cap) return false;
        memcpy(out + *used, data, size);
        *used += size;
        return true;
      },
      key_, body);
}

bool ShakesActivity::keyedRequest(const char* url, const char* body, shakes::Stand& out) {
  return keyedRequest(url, body, out.json, shakes::kStandCap, out.length);
}

void ShakesActivity::adoptGear(std::unique_ptr<shakes::Stand> incoming) {
  incoming->fetchedAt = deviceClock();
  gear_ = std::move(incoming);
  writeStored(kGearPath, *gear_);
  hasGear_ = true;
  gearThisBoot_ = true;
  gearMillis_ = millis();
}

void ShakesActivity::showKeyedError(const shakes::Json& reply, const int status, const char* headline) {
  if (status == 401) {
    unpair();
    showNotice(toybox::localize("PAIR AGAIN"), toybox::localize("The server no longer knows this reader."),
               toybox::localize("ACCOUNT"), shakesui::ActionAccount);
    return;
  }
  char error[24];
  reply["fehler"].text(error, sizeof(error));
  const char* known = shakesui::moveError(status, error);
  char why[96];
  if (known != nullptr) {
    snprintf(why, sizeof(why), "%s", toybox::localize(known));
  } else {
    snprintf(why, sizeof(why), toybox::localize("The server did not answer (HTTP %d)."), status);
  }
  showResult(headline, why);
}

void ShakesActivity::fetchGear(const bool quiet) {
  auto url = makeUniqueNoThrow<char[]>(shakes::kUrlCap);
  auto incoming = makeUniqueNoThrow<shakes::Stand>();
  if (!url || !incoming || !shakes::buildGearUrl(server_, false, url.get(), shakes::kUrlCap)) return;
  const bool ok = keyedRequest(url.get(), nullptr, *incoming);
  if (ok && shakes::usableGear(*incoming)) {
    adoptGear(std::move(incoming));
    if (!quiet) view_ = View::Pages;
    return;
  }
  if (!quiet) showKeyedError(incoming->root(), HttpDownloader::lastStatus(), toybox::localize("NO ANSWER"));
}

void ShakesActivity::moveItem() {
  shakes::Move move;
  // Die Liste kann seit dem Antippen neu geladen sein.
  if (!hasGear_ || !shakes::planMove(*gear_, item_, move) || move.item != itemId_) {
    showResult(toybox::localize("NOTHING MOVED"), toybox::localize("Something changed in the game. Look again."));
    return;
  }
  auto url = makeUniqueNoThrow<char[]>(shakes::kUrlCap);
  auto incoming = makeUniqueNoThrow<shakes::Stand>();
  char body[96];
  if (!url || !incoming || !shakes::buildGearUrl(server_, true, url.get(), shakes::kUrlCap) ||
      !shakes::buildMoveBody(move, body, sizeof(body))) {
    showResult(toybox::localize("NOTHING MOVED"), toybox::localize("Out of memory."));
    return;
  }
  const bool ok = keyedRequest(url.get(), body, *incoming);
  const int status = HttpDownloader::lastStatus();
  if (ok && shakes::usableGear(*incoming)) {
    adoptGear(std::move(incoming));
    if (!shakes::moveArrived(*gear_, move)) {
      showResult(toybox::localize("NOTHING MOVED"), toybox::localize("The server changed nothing."));
      return;
    }
    showResult(toybox::localize(move.wear ? "PUT ON" : "TAKEN OFF"),
               toybox::localize(move.wear ? "You are wearing it now." : "It is in your backpack now."));
    return;
  }
  // Ohne verständliche Antwort weiß niemand, ob der Zug ankam.
  if (ok || status == 0 || status == 500 || status == 502 || status == 504) {
    showUnclear();
    return;
  }
  showKeyedError(incoming->root(), status, toybox::localize("NOTHING MOVED"));
  // Nach "veraltet" gleich die neue Liste holen, die Meldung bleibt stehen.
  if (status == 409) fetchGear(true);
}

shakes::Json ShakesActivity::fight() const { return shakes::Json::parse(fightJson_.get(), fightLength_)["kampf"]; }

void ShakesActivity::fetchFights() {
  auto url = makeUniqueNoThrow<char[]>(shakes::kUrlCap);
  auto incoming = makeUniqueNoThrow<shakes::Stand>();
  if (!url || !incoming || !shakes::buildFightsUrl(server_, 0, url.get(), shakes::kUrlCap)) {
    showResult(toybox::localize("NO ANSWER"), toybox::localize("Out of memory."));
    return;
  }
  const bool ok = keyedRequest(url.get(), nullptr, *incoming);
  if (ok && incoming->root()["kaempfe"].exists()) {
    fights_ = std::move(incoming);
    view_ = View::Fights;
    return;
  }
  showKeyedError(incoming->root(), HttpDownloader::lastStatus(), toybox::localize("NO ANSWER"));
}

void ShakesActivity::fetchFight() {
  // Zu groß für den Stack und nur während der Wiedergabe gebraucht.
  if (!fightJson_) fightJson_ = makeUniqueNoThrow<char[]>(shakes::kFightCap);
  if (!frame_) frame_ = makeUniqueNoThrow<shakes::Frame>();
  auto url = makeUniqueNoThrow<char[]>(shakes::kUrlCap);
  if (!url || !fightJson_ || !frame_ || !shakes::buildFightsUrl(server_, fightId_, url.get(), shakes::kUrlCap)) {
    showResult(toybox::localize("NO ANSWER"), toybox::localize("Out of memory."));
    return;
  }
  const bool ok = keyedRequest(url.get(), nullptr, fightJson_.get(), shakes::kFightCap, fightLength_);
  const int status = HttpDownloader::lastStatus();
  steps_ = ok ? shakes::fightSteps(fight()) : 0;
  if (steps_ > 0) {
    view_ = View::Fight;
    loadPictureTable();
    stepFight(0);
    return;
  }
  if (status == 404) {
    showResult(toybox::localize("NO ANSWER"), toybox::localize("This fight is no longer saved."));
    return;
  }
  showKeyedError(shakes::Json::parse(fightJson_.get(), fightLength_), status, toybox::localize("NO ANSWER"));
}

void ShakesActivity::stepFight(const int step) {
  step_ = step < steps_ ? step : steps_ - 1;
  shakes::fightFrame(fight(), step_, *frame_);
  requestUpdate();
}

void ShakesActivity::loadPictureTable() {
  pictures_ = false;
  if (!pictureTable_) pictureTable_ = makeUniqueNoThrow<shakes::Stand>();
  char path[64];
  snprintf(path, sizeof(path), "%s/zuordnung.json", shakes::kSpriteDir);
  if (!pictureTable_ || !Storage.exists(path)) return;
  pictureTable_->length = Storage.readFileToBuffer(path, pictureTable_->json, shakes::kStandCap);
  pictures_ = pictureTable_->root()["monster_bereiche"].exists();
}

void ShakesActivity::drawFighters() const {
  for (int i = 0; i < 2; ++i) {
    const shakes::Fighter& who = frame_->fighters[i];
    const char* figure = shakes::figureFor(who, pictureTable_->root());
    const bool classFigure = !shakes::facesLeft(figure);
    const bool winner = frame_->done && (i == 0) == frame_->won;
    const char* face = who.life <= 0 && frame_->done ? "ko"
                       : who.hurt                    ? "hurt"
                       : winner && classFigure       ? "win"
                                                     : "normal";
    // Die beiden sollen sich ansehen: links nach rechts, rechts nach links.
    const bool mirrored = shakes::facesLeft(figure) == (i == 0);
    const auto& where = sprites_[i];
    shakes::drawSprite(renderer, figure, face, where.x, where.y, where.width, where.height, mirrored);
  }
}

void ShakesActivity::showPage(const shakesui::Page page) {
  current_ = page;
  view_ = View::Pages;
  requestUpdate();
}

void ShakesActivity::startRequest(const Request request) {
  if (WiFi.status() == WL_CONNECTED) {
    queueRequest(request);
    return;
  }
  WiFi.mode(WIFI_STA);
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this, request](const ActivityResult& result) {
                           if (result.isCancelled) {
                             requestUpdate();
                             return;
                           }
                           queueRequest(request);
                         });
}

void ShakesActivity::queueRequest(const Request request) {
  showNotice(toybox::localize("ONE MOMENT"), toybox::localize("Asking the server."));
  view_ = View::Busy;
  queued_ = request;
  requestUpdate();
}

std::unique_ptr<shakes::Snapshot> ShakesActivity::exchange(const char* url, int64_t* winner, const bool login,
                                                           const bool action) {
  // Erst in einen eigenen Puffer lesen: ein Fehlschlag lässt den alten Stand stehen.
  auto incoming = makeUniqueNoThrow<shakes::Snapshot>();
  auto parser = incoming ? makeUniqueNoThrow<shakes::ResponseParser>(incoming->save) : nullptr;
  if (!parser) {
    LOG_ERR("SHAKES", "OOM: request");
    showNotice(toybox::localize("NO ANSWER"), toybox::localize("Out of memory."));
    return nullptr;
  }

  shakes::ResponseParser* sink = parser.get();
  const bool fetched = HttpDownloader::fetchUrl(std::string(url), [sink](const uint8_t* data, size_t length) {
    sink->feed(reinterpret_cast<const char*>(data), length);
    return true;
  });
  if (!fetched && action) {
    showUnclear();
    return nullptr;
  }
  if (!fetched) {
    char why[96];
    snprintf(why, sizeof(why), toybox::localize("The server did not answer (HTTP %d)."), HttpDownloader::lastStatus());
    showNotice(toybox::localize("NO ANSWER"), why, canShow() ? "OK" : toybox::localize("ACCOUNT"),
               canShow() ? shakesui::ActionBack : shakesui::ActionAccount);
    return nullptr;
  }

  switch (parser->finish()) {
    case shakes::Outcome::Ok:
      break;
    case shakes::Outcome::SessionExpired:
      session_[0] = '\0';
      saveConfig();
      // Gekoppelt reicht ein Tipp zum Anmelden, von selbst passiert es nie.
      showNotice(toybox::localize("SIGNED OUT"), toybox::localize("The character was used on another device."),
                 paired() ? toybox::localize("SIGN IN") : toybox::localize("ACCOUNT"),
                 paired() ? shakesui::ActionLogin : shakesui::ActionAccount);
      return nullptr;
    case shakes::Outcome::WrongPassword:
      showNotice(toybox::localize("WRONG PASSWORD"), toybox::localize("The server rejected the password."),
                 toybox::localize("ACCOUNT"), shakesui::ActionAccount);
      return nullptr;
    case shakes::Outcome::UnknownPlayer:
      showNotice(toybox::localize("UNKNOWN CHARACTER"), toybox::localize("The server does not know this name."),
                 toybox::localize("ACCOUNT"), shakesui::ActionAccount);
      return nullptr;
    case shakes::Outcome::BackpackFull:
      showNotice(toybox::localize("BACKPACK FULL"), toybox::localize("You cannot take the item from this quest."),
                 toybox::localize("ACCEPT ANYWAY"), shakesui::ActionForce);
      return nullptr;
    case shakes::Outcome::TooTired:
      showResult(toybox::localize("TOO TIRED"), toybox::localize("Not enough thirst for adventure."));
      return nullptr;
    case shakes::Outcome::NoMushrooms:
      showResult(toybox::localize("NO MUSHROOMS"), toybox::localize("You cannot pay for a beer."));
      return nullptr;
    case shakes::Outcome::NotThirsty:
      showResult(toybox::localize("NOT THIRSTY"), toybox::localize("Your thirst for adventure is still high enough."));
      return nullptr;
    case shakes::Outcome::MaxBeers:
      showResult(toybox::localize("NO MORE BEER"), toybox::localize("That was the last beer for today."));
      return nullptr;
    case shakes::Outcome::NoQuest:
      showResult(toybox::localize("NOTHING TO COLLECT"), toybox::localize("No quest is open."));
      return nullptr;
    case shakes::Outcome::ServerError:
      showNotice(toybox::localize("SERVER SAYS NO"), parser->error(), canShow() ? "OK" : toybox::localize("ACCOUNT"),
                 canShow() ? shakesui::ActionBack : shakesui::ActionAccount);
      return nullptr;
    case shakes::Outcome::BadResponse:
      if (action) {
        showUnclear();
        return nullptr;
      }
      showNotice(toybox::localize("NO ANSWER"), toybox::localize("That was not a game server. Check the address."),
                 toybox::localize("ACCOUNT"), shakesui::ActionAccount);
      return nullptr;
  }

  if (login) {
    if (strlen(parser->session()) != shakes::kSessionLen) {
      showNotice(toybox::localize("NO ANSWER"), toybox::localize("That was not a game server. Check the address."),
                 toybox::localize("ACCOUNT"), shakesui::ActionAccount);
      return nullptr;
    }
    snprintf(session_, sizeof(session_), "%s", parser->session());
    saveConfig();
  }
  incoming->size = sizeof(shakes::Snapshot);
  incoming->fetchedAt = deviceClock();
  // Aktionen schicken weder Namen noch Gilde mit.
  const char* name = parser->name()[0] != '\0' ? parser->name() : hasData_ ? snapshot_->name : user_;
  snprintf(incoming->name, sizeof(incoming->name), "%s", name);
  const char* guild = parser->guild()[0] != '\0'               ? parser->guild()
                      : hasData_ && incoming->save.at(435) > 0 ? snapshot_->guild
                                                               : "";
  snprintf(incoming->guild, sizeof(incoming->guild), "%s", guild);
  if (winner != nullptr) *winner = parser->winner();
  return incoming;
}

void ShakesActivity::adopt(std::unique_ptr<shakes::Snapshot> incoming) {
  snapshot_ = std::move(incoming);
  saveSnapshot();
  hasData_ = true;
  fetchedThisBoot_ = true;
  fetchedMillis_ = millis();
  view_ = View::Pages;
  shownMinutes_ = minuteSignature();
}

void ShakesActivity::runRequest() {
  const Request request = queued_;
  queued_ = Request::None;
  requestUpdateAndWait();

  if (request == Request::Pair) {
    startPairing();
    return;
  }
  if (request == Request::Fights) {
    fetchFights();
    return;
  }
  if (request == Request::Fight) {
    fetchFight();
    return;
  }
  if (request == Request::Gear) {
    fetchGear(false);
    return;
  }
  if (request == Request::Move) {
    moveItem();
    return;
  }
  if (request == Request::PairCheck || request == Request::Stand) {
    fetchStand(false);
    return;
  }

  auto url = makeUniqueNoThrow<char[]>(shakes::kUrlCap);
  if (!url) {
    LOG_ERR("SHAKES", "OOM: request");
    showNotice(toybox::localize("NO ANSWER"), toybox::localize("Out of memory."));
    return;
  }

  bool built = false;
  if (request == Request::Login) {
    char nonce[17];
    snprintf(nonce, sizeof(nonce), "%08lx%08lx", static_cast<unsigned long>(esp_random()),
             static_cast<unsigned long>(esp_random()));
    built = shakes::buildLoginUrl(server_, user_, password_, nonce, url.get(), shakes::kUrlCap);
  } else {
    built = shakes::buildPollUrl(server_, session_, url.get(), shakes::kUrlCap);
  }
  if (!built) {
    showNotice(toybox::localize("CHECK ACCOUNT"), toybox::localize("Server, name or password cannot be sent."),
               toybox::localize("ACCOUNT"), shakesui::ActionAccount);
    return;
  }

  auto incoming = exchange(url.get(), nullptr, request == Request::Login);
  if (!incoming) return;

  // Vor einer Aktion zählt der frische Stand: das Angebot kann sich am
  // anderen Gerät geändert haben.
  if (request == Request::Accept) {
    const bool same = hasData_ && shakes::sameQuest(snapshot_->save, incoming->save, quest_);
    adopt(std::move(incoming));
    if (snapshot_->save.at(45) != 0) {
      showResult(toybox::localize("ALREADY BUSY"), toybox::localize("Your hero is already doing something else."));
      return;
    }
    if (!same) {
      showResult(toybox::localize("NOTHING ACCEPTED"),
                 toybox::localize("The offer has changed. Look again and choose."));
      return;
    }
    acceptQuest();
    return;
  }
  adopt(std::move(incoming));
  if (request == Request::Collect) collectQuest();
  if (request == Request::Beer) buyBeer();
}

void ShakesActivity::showResult(const char* headline, const char* detail) {
  showNotice(headline, detail, "OK", shakesui::ActionBack);
}

void ShakesActivity::showUnclear() {
  showNotice(toybox::localize("UNCLEAR"), toybox::localize("No answer. Refresh to see whether it worked."),
             toybox::localize("REFRESH"), shakesui::ActionRefresh);
}

void ShakesActivity::buyBeer() {
  if (!shakes::beerPossible(snapshot_->save)) {
    showResult(toybox::localize("NOT THIRSTY"), toybox::localize("No beer can be bought right now."));
    return;
  }
  auto url = makeUniqueNoThrow<char[]>(shakes::kUrlCap);
  if (!url || !shakes::buildBeerUrl(server_, session_, url.get(), shakes::kUrlCap)) return;
  auto incoming = exchange(url.get(), nullptr, false, true);
  if (!incoming) return;
  adopt(std::move(incoming));
  char text[96];
  snprintf(text, sizeof(text), toybox::localize("Thirst: %lld min. Mushrooms: %lld."),
           static_cast<long long>(snapshot_->save.at(456) / 60), static_cast<long long>(snapshot_->save.at(14)));
  showResult(toybox::localize("CHEERS"), text);
}

void ShakesActivity::acceptQuest() {
  auto url = makeUniqueNoThrow<char[]>(shakes::kUrlCap);
  if (!url || !shakes::buildStartUrl(server_, session_, quest_, force_, url.get(), shakes::kUrlCap)) return;
  auto incoming = exchange(url.get(), nullptr, false, true);
  if (!incoming) return;
  adopt(std::move(incoming));
  // Ohne Reisezeit ist der Auftrag sofort fertig, wie in der Handy-Ansicht.
  if (shakes::questDone(snapshot_->save)) collectQuest();
}

void ShakesActivity::collectQuest() {
  // Nur fertige Aufträge: einen laufenden abzuschließen kostet Pilze.
  if (!shakes::questDone(snapshot_->save)) return;
  const int running = static_cast<int>(snapshot_->save.at(46));
  if (running < 1 || running > 3) return;
  const int64_t xp = snapshot_->save.at(280 + running - 1);
  const int64_t gold = snapshot_->save.at(283 + running - 1) / 100;
  const int64_t self = snapshot_->save.at(1);

  auto url = makeUniqueNoThrow<char[]>(shakes::kUrlCap);
  if (!url || !shakes::buildFinishUrl(server_, session_, url.get(), shakes::kUrlCap)) return;
  int64_t winner = 0;
  auto incoming = exchange(url.get(), &winner, false, true);
  if (!incoming) return;
  adopt(std::move(incoming));

  if (winner != self) {
    showResult(toybox::localize("DEFEATED"), toybox::localize("The quest is lost. No reward."));
    return;
  }
  char have[24], coins[24], reward[96];
  shakes::formatNumber(xp, have, sizeof(have));
  shakes::formatNumber(gold, coins, sizeof(coins));
  snprintf(reward, sizeof(reward), toybox::localize("%s XP and %s gold."), have, coins);
  showResult(toybox::localize("VICTORY"), reward);
}

void ShakesActivity::showNotice(const char* headline, const char* detail, const char* actionLabel,
                                const fui::ActionId action) {
  snprintf(noticeHead_, sizeof(noticeHead_), "%s", headline);
  snprintf(noticeBody_, sizeof(noticeBody_), "%s", detail);
  noticeAction_ = actionLabel;
  noticeActionId_ = action;
  view_ = View::Notice;
}

int64_t ShakesActivity::age() const {
  if (fetchedThisBoot_) return (millis() - fetchedMillis_) / 1000;
  const int64_t now = deviceClock();
  if (now == 0 || snapshot_->fetchedAt == 0 || now < snapshot_->fetchedAt) return -1;
  return now - snapshot_->fetchedAt;
}

// Ohne bekanntes Alter laufen die Restzeiten ab dem Abruf.
int64_t ShakesActivity::serverNow() const {
  const int64_t seconds = age();
  return snapshot_->save.at(2) + (seconds > 0 ? seconds : 0);
}

int64_t ShakesActivity::standAge() const {
  if (standThisBoot_) return (millis() - standMillis_) / 1000;
  const int64_t now = deviceClock();
  if (now == 0 || stand_->fetchedAt == 0 || now < stand_->fetchedAt) return -1;
  return now - stand_->fetchedAt;
}

int64_t ShakesActivity::gearAge() const {
  if (gearThisBoot_) return (millis() - gearMillis_) / 1000;
  const int64_t now = deviceClock();
  if (now == 0 || gear_->fetchedAt == 0 || now < gear_->fetchedAt) return -1;
  return now - gear_->fetchedAt;
}

int64_t ShakesActivity::standNow() const {
  const int64_t seconds = standAge();
  return stand_->root()["zeit"].number() + (seconds > 0 ? seconds : 0);
}

// Ändert sich genau dann, wenn das Alter oder eine Restzeit eine neue Minute zeigt.
uint32_t ShakesActivity::minuteSignature() const {
  // Die Zeiten des Lesezugangs ändern sich mit seinem Alter.
  const auto standMinutes = static_cast<uint32_t>(hasStand_ ? standAge() / 60 : 0);
  if (!hasData_) return standMinutes;
  const int64_t now = serverNow();
  auto signature = static_cast<uint32_t>(age() / 60) * 31 + standMinutes;
  for (const int index : {47, 451, 459, 460, 496, 497, 498, 572, 595}) {
    signature = signature * 31 + static_cast<uint32_t>((shakes::secondsLeft(snapshot_->save.at(index), now) + 59) / 60);
  }
  return signature;
}

void ShakesActivity::editField(const fui::ActionId field) {
  const char* title = toybox::localize("Server");
  std::string initial = server_;
  size_t cap = sizeof(server_) - 1;
  InputType type = InputType::Url;
  if (field == shakesui::ActionName) {
    title = toybox::localize("Character");
    initial = user_;
    cap = sizeof(user_) - 1;
    type = InputType::Text;
  } else if (field == shakesui::ActionPassword) {
    title = toybox::localize("Password");
    initial.clear();
    cap = sizeof(password_) - 1;
    type = InputType::Password;
  }
  startActivityForResult(std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, title, initial, cap, type),
                         [this, field](const ActivityResult& result) {
                           if (!result.isCancelled) {
                             const std::string& text = std::get<KeyboardResult>(result.data).text;
                             if (field == shakesui::ActionServer) {
                               char normalized[shakes::kServerCap] = {};
                               if (shakes::normalizeServer(text.c_str(), normalized, sizeof(normalized))) {
                                 memcpy(server_, normalized, sizeof(server_));
                               } else {
                                 server_[0] = '\0';
                               }
                             } else if (field == shakesui::ActionName) {
                               snprintf(user_, sizeof(user_), "%s", text.c_str());
                             } else {
                               snprintf(password_, sizeof(password_), "%s", text.c_str());
                             }
                             // Die alte Sitzung gehört zu den alten Angaben.
                             session_[0] = '\0';
                             forgetSnapshot();
                             // Name und Passwort ändern nichts an der Kopplung.
                             if (field == shakesui::ActionServer) {
                               unpair();
                             } else {
                               saveConfig();
                             }
                           }
                           requestUpdate();
                         });
}

void ShakesActivity::handleAction(const fui::ActionId action, const int value) {
  switch (action) {
    case shakesui::ActionPage:
      if (value >= 0 && value < shakesui::kPages) showPage(static_cast<shakesui::Page>(value));
      break;
    case shakesui::ActionRefresh:
      startRequest(!paired() ? Request::Poll : current_ == shakesui::Page::Gear ? Request::Gear : Request::Stand);
      break;
    case shakesui::ActionAccount:
      view_ = View::Account;
      requestUpdate();
      break;
    case shakesui::ActionQuest:
      if (value >= 1 && value <= 3) {
        quest_ = value;
        force_ = false;
        view_ = View::Quest;
        requestUpdate();
      }
      break;
    case shakesui::ActionAccept:
    case shakesui::ActionForce:
      force_ = action == shakesui::ActionForce;
      startRequest(Request::Accept);
      break;
    case shakesui::ActionBeer:
      view_ = View::Beer;
      requestUpdate();
      break;
    case shakesui::ActionFights:
      startRequest(Request::Fights);
      break;
    case shakesui::ActionFight: {
      const int64_t id = fights_ ? shakes::fightId(*fights_, value) : 0;
      if (id > 0) {
        fightId_ = id;
        startRequest(Request::Fight);
      }
      break;
    }
    case shakesui::ActionFightNext:
      stepFight(step_ + 1);
      break;
    case shakesui::ActionFightAgain:
      stepFight(0);
      break;
    case shakesui::ActionFightEnd:
      stepFight(steps_ - 1);
      break;
    case shakesui::ActionItem:
      if (hasGear_ && shakes::gearItem(*gear_, value).exists()) {
        item_ = value;
        itemId_ = shakes::gearItem(*gear_, value)["id"].number();
        view_ = View::Item;
        requestUpdate();
      }
      break;
    case shakesui::ActionMove:
      startRequest(Request::Move);
      break;
    case shakesui::ActionBuyBeer:
      startRequest(Request::Beer);
      break;
    case shakesui::ActionCollect:
      startRequest(Request::Collect);
      break;
    case shakesui::ActionPair:
      if (server_[0] != '\0') startRequest(Request::Pair);
      break;
    case shakesui::ActionPairCheck:
      startRequest(Request::PairCheck);
      break;
    case shakesui::ActionUnpair:
      unpair();
      view_ = View::Account;
      requestUpdate();
      break;
    case shakesui::ActionBack:
      if (view_ == View::Fight) {
        view_ = View::Fights;
        requestUpdate();
        break;
      }
      showPage(current_);
      break;
    case shakesui::ActionLogin:
      if (server_[0] != '\0' && user_[0] != '\0' && password_[0] != '\0') startRequest(Request::Login);
      break;
    case shakesui::ActionServer:
    case shakesui::ActionName:
    case shakesui::ActionPassword:
      editField(action);
      break;
    default:
      break;
  }
}

void ShakesActivity::goBack() {
  if (view_ == View::Fight) {
    view_ = View::Fights;
    requestUpdate();
    return;
  }
  // Von Konto, Angebot und Meldungen zurück zum Stand, von einer Unterseite zur
  // Übersicht.
  if (canShow() && view_ != View::Pages && view_ != View::Pair) {
    showPage(current_);
    return;
  }
  if (view_ == View::Pages && current_ != shakesui::Page::Now) {
    showPage(shakesui::Page::Now);
    return;
  }
  shelf::leave(renderer, mappedInput);
}

void ShakesActivity::loop() {
  if (queued_ != Request::None) {
    const Request request = queued_;
    runRequest();
    // Nach einer Anmeldung oder Aktion soll auch der Lesezugang aktuell sein.
    if (paired() && (request == Request::Login || request == Request::Accept || request == Request::Collect ||
                     request == Request::Beer)) {
      fetchStand(true);
    }
    requestUpdate();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    goBack();
    return;
  }
  if (view_ == View::Pages) {
    const auto swipe = mappedInput.wasSwipe();
    const int page = static_cast<int>(current_);
    if (swipe == MappedInputManager::SwipeDir::Left) {
      showPage(static_cast<shakesui::Page>((page + 1) % shakesui::kPages));
      return;
    }
    if (swipe == MappedInputManager::SwipeDir::Right) {
      showPage(static_cast<shakesui::Page>((page + shakesui::kPages - 1) % shakesui::kPages));
      return;
    }
    if (millis() - checkedAt_ >= 1000) {
      checkedAt_ = millis();
      const uint32_t minutes = minuteSignature();
      if (minutes != shownMinutes_) {
        shownMinutes_ = minutes;
        requestUpdate();
      }
    }
  }

  int tapX = 0;
  int tapY = 0;
  if (!mappedInput.wasScreenTapped(tapX, tapY) || !interactionsReady_) return;
  fui::InputSnapshot input;
  input.touchReleased = true;
  input.touchX = static_cast<int16_t>(tapX);
  input.touchY = static_cast<int16_t>(tapY);
  const auto event = interactions_.route(input);
  handleAction(event.action, event.value);
}

void ShakesActivity::render(RenderLock&&) {
  renderer.clearScreen();
  auto target = toybox::makeTarget(renderer, toybox::readingChromeFaces());
  const fui::InputSnapshot noInput{};
  interactionsReady_ = false;
  toybox::Frame frame(target, target.deviceContext(), noInput, interactions_);
  toybox::Screen screen(frame);

  switch (view_) {
    case View::Account: {
      shakesui::AccountModel model;
      model.server = server_;
      model.name = user_;
      model.hasPassword = password_[0] != '\0';
      model.paired = paired();
      model.canPair = server_[0] != '\0';
      model.canLogin = server_[0] != '\0' && user_[0] != '\0' && password_[0] != '\0';
      shakesui::buildAccount(screen, model);
      break;
    }
    case View::Pair: {
      shakesui::PairModel model;
      model.code = code_;
      model.pending = pairPending_;
      shakesui::buildPair(screen, model);
      break;
    }
    case View::Busy:
    case View::Notice: {
      shakesui::NoticeModel model;
      model.headline = noticeHead_;
      model.detail = noticeBody_;
      model.actionLabel = noticeAction_;
      model.action = noticeActionId_;
      shakesui::buildNotice(screen, model);
      break;
    }
    case View::Quest: {
      shakesui::buildQuest(snapshot_->save, quest_, *page_);
      char title[32];
      snprintf(title, sizeof(title), "%s %d", toybox::localize("Quest"), quest_);
      shakesui::ConfirmModel model;
      model.title = title;
      model.data = page_.get();
      model.label = toybox::localize("ACCEPT QUEST");
      model.action = shakesui::ActionAccept;
      shakesui::buildConfirmScreen(screen, model);
      break;
    }
    case View::Beer: {
      shakesui::buildBeer(snapshot_->save, *page_);
      shakesui::ConfirmModel model;
      model.title = toybox::localize("Beer");
      model.data = page_.get();
      model.label = toybox::localize("PAY 1 MUSHROOM");
      model.action = shakesui::ActionBuyBeer;
      shakesui::buildConfirmScreen(screen, model);
      break;
    }
    case View::Item: {
      shakesui::buildGearItem(*gear_, item_, *page_);
      shakesui::ConfirmModel model;
      model.title = shakesui::gearTitle(*gear_, item_);
      model.data = page_.get();
      model.action = shakesui::ActionMove;
      shakes::Move move;
      if (shakes::planMove(*gear_, item_, move)) {
        model.label = move.wear ? toybox::localize("PUT ON ITEM") : toybox::localize("TAKE OFF");
      }
      shakesui::buildConfirmScreen(screen, model);
      break;
    }
    case View::Fights:
      shakesui::buildFightList(*fights_, *page_);
      shakesui::buildFightList(screen, *page_);
      break;
    case View::Fight: {
      const shakes::Json data = fight();
      shakesui::FightModel model;
      model.title = shakesui::fightKind(data);
      model.frame = frame_.get();
      model.pictures = pictures_;
      model.sprites = sprites_;
      if (frame_->done) {
        shakesui::buildLoot(data, *page_);
        model.loot = page_.get();
      }
      if (pictures_) {
        shakesui::buildFight(screen, model);
        drawFighters();
      } else {
        shakesui::buildFightText(screen, model);
      }
      break;
    }
    case View::Pages:
      showPageData(screen);
      break;
  }

  interactionsReady_ = true;
  toybox::reportOverflow(interactions_, "S&F");
  renderer.displayBuffer();
}

void ShakesActivity::showPageData(toybox::Screen& screen) {
  // Gekoppelt zeigen die Seiten den Lesezugang. Taverne und Gegenstände
  // kommen aus der letzten Anmeldung, sobald es eine gab.
  // Die Items kommen gekoppelt immer aus dem Gerätezugang.
  const bool gearPage = current_ == shakesui::Page::Gear && paired();
  const bool fromStand = hasStand_ && (!hasData_ || current_ != shakesui::Page::Tavern);
  if (gearPage) {
    page_->count = 0;
    if (hasGear_) {
      shakesui::buildGearPage(*gear_, *page_);
    } else {
      shakesui::Writer w{*page_};
      w.text(toybox::localize("No items loaded yet."), "");
    }
  } else if (fromStand) {
    shakesui::buildDevicePage(*stand_, current_, standNow(), *page_);
  } else {
    shakesui::buildPage(*snapshot_, current_, serverNow(), *page_);
  }
  char ageText[64];
  int64_t seconds = fromStand ? standAge() : age();
  if (gearPage && hasGear_) seconds = gearAge();
  if (seconds < 0) {
    snprintf(ageText, sizeof(ageText), "%s", toybox::localize("age unknown"));
  } else if (seconds < 60) {
    snprintf(ageText, sizeof(ageText), "%s", toybox::localize("just now"));
  } else {
    char duration[32];
    shakes::formatDuration(seconds - seconds % 60, duration, sizeof(duration));
    snprintf(ageText, sizeof(ageText), toybox::localize("%s ago"), duration);
  }
  char subtitle[112];
  char standName[48] = {};
  if (fromStand) stand_->root()["figur"]["name"].text(standName, sizeof(standName));
  snprintf(subtitle, sizeof(subtitle), "%s, %s", fromStand ? standName : snapshot_->name, ageText);
  shakesui::PageModel model;
  model.subtitle = subtitle;
  model.page = current_;
  model.data = page_.get();

  shakesui::PageModel::Offer offers[3];
  char titles[3][48], rewards[3][64];
  const shakes::Save& save = snapshot_->save;
  model.login = fromStand && password_[0] != '\0' && current_ == shakesui::Page::Tavern;
  model.fights = paired() && current_ == shakesui::Page::Hero;
  if (gearPage) {
    model.load = !hasGear_;
    if (hasGear_) model.hint = toybox::localize("Tap an item to change it.");
  } else if (current_ == shakesui::Page::Gear) {
    model.hint = toybox::localize("Pair the reader to change items.");
  }
  if (!fromStand && current_ == shakesui::Page::Tavern) {
    model.beer = true;
    model.beerEnabled = shakes::beerPossible(save);
    if (save.at(45) == 0) {
      for (int i = 0; i < 3; ++i) {
        char duration[24], xp[24], gold[24];
        shakes::formatDuration(save.at(241 + i), duration, sizeof(duration));
        shakes::formatNumber(save.at(280 + i), xp, sizeof(xp));
        shakes::formatNumber(save.at(283 + i) / 100, gold, sizeof(gold));
        const bool item = save.low(244 + 12 * i) > 0;
        snprintf(titles[i], sizeof(titles[i]), "%s %d: %s%s%s", toybox::localize("Quest"), i + 1, duration,
                 item ? " + " : "", item ? toybox::localize("item") : "");
        snprintf(rewards[i], sizeof(rewards[i]), "XP %s, %s %s", xp, toybox::localize("Gold"), gold);
        offers[i] = {titles[i], rewards[i], save.at(241 + i) <= save.at(456)};
      }
      model.offers = offers;
    }
    model.collect = save.at(45) == 2 && shakes::secondsLeft(save.at(47), serverNow()) == 0;
  }
  shakesui::buildPageScreen(screen, model);
}
