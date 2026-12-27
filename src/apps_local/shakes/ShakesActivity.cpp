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

namespace fui = freeink::ui;

namespace {

// Kennwort verschleiert mit dem Geräteschlüssel, wie die anderen Zugänge.
constexpr const char* kConfigPath = "/.crosspoint/shakes.cfg";
constexpr size_t kConfigCap = 512;
// Der letzte Spielstand, damit er auch ohne Netz lesbar ist.
constexpr const char* kSnapshotPath = "/.crosspoint/shakes.dat";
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
  if (!snapshot_ || !page_) {
    LOG_ERR("SHAKES", "OOM: snapshot");
    showNotice(toybox::localize("NO ANSWER"), toybox::localize("Out of memory."));
    requestUpdate();
    return;
  }
  loadConfig();
  loadSnapshot();
  view_ = hasData_ ? View::Pages : View::Account;
  requestUpdate();
  // Mit gespeichertem Stand bleibt das Funkmodul aus, bis jemand aktualisiert.
  if (!hasData_ && session_[0] != '\0') startRequest(Request::Poll);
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
    showNotice(toybox::localize("NO ANSWER"), why, hasData_ ? "OK" : toybox::localize("ACCOUNT"),
               hasData_ ? shakesui::ActionBack : shakesui::ActionAccount);
    return nullptr;
  }

  switch (parser->finish()) {
    case shakes::Outcome::Ok:
      break;
    case shakes::Outcome::SessionExpired:
      session_[0] = '\0';
      saveConfig();
      showNotice(toybox::localize("SIGNED OUT"), toybox::localize("The character was used on another device."),
                 toybox::localize("ACCOUNT"), shakesui::ActionAccount);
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
      showNotice(toybox::localize("SERVER SAYS NO"), parser->error(), hasData_ ? "OK" : toybox::localize("ACCOUNT"),
                 hasData_ ? shakesui::ActionBack : shakesui::ActionAccount);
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

// Ändert sich genau dann, wenn das Alter oder eine Restzeit eine neue Minute zeigt.
uint32_t ShakesActivity::minuteSignature() const {
  const int64_t now = serverNow();
  auto signature = static_cast<uint32_t>(age() / 60);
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
                             saveConfig();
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
      startRequest(Request::Poll);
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
    case shakesui::ActionBuyBeer:
      startRequest(Request::Beer);
      break;
    case shakesui::ActionCollect:
      startRequest(Request::Collect);
      break;
    case shakesui::ActionBack:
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
  // Von Konto, Angebot und Meldungen zurück zum Stand, von einer Unterseite zur
  // Übersicht.
  if (hasData_ && view_ != View::Pages) {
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
    runRequest();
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
      model.canLogin = server_[0] != '\0' && user_[0] != '\0' && password_[0] != '\0';
      shakesui::buildAccount(screen, model);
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
    case View::Pages: {
      shakesui::buildPage(*snapshot_, current_, serverNow(), *page_);
      char ageText[64];
      const int64_t seconds = age();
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
      snprintf(subtitle, sizeof(subtitle), "%s, %s", snapshot_->name, ageText);
      shakesui::PageModel model;
      model.subtitle = subtitle;
      model.page = current_;
      model.data = page_.get();

      shakesui::PageModel::Offer offers[3];
      char titles[3][48], rewards[3][64];
      const shakes::Save& save = snapshot_->save;
      if (current_ == shakesui::Page::Tavern) {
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
      break;
    }
  }

  interactionsReady_ = true;
  toybox::reportOverflow(interactions_, "S&F");
  renderer.displayBuffer();
}
