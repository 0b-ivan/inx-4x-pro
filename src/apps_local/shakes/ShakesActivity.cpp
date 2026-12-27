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

void ShakesActivity::runRequest() {
  const Request request = queued_;
  queued_ = Request::None;
  requestUpdateAndWait();

  auto url = makeUniqueNoThrow<char[]>(shakes::kUrlCap);
  // Erst in einen eigenen Puffer lesen: ein Fehlschlag lässt den alten Stand stehen.
  auto incoming = makeUniqueNoThrow<shakes::Snapshot>();
  auto parser = incoming ? makeUniqueNoThrow<shakes::ResponseParser>(incoming->save) : nullptr;
  if (!url || !parser) {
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

  shakes::ResponseParser* sink = parser.get();
  const bool fetched = HttpDownloader::fetchUrl(std::string(url.get()), [sink](const uint8_t* data, size_t length) {
    sink->feed(reinterpret_cast<const char*>(data), length);
    return true;
  });
  if (!fetched) {
    char why[96];
    snprintf(why, sizeof(why), toybox::localize("The server did not answer (HTTP %d)."), HttpDownloader::lastStatus());
    showNotice(toybox::localize("NO ANSWER"), why, toybox::localize("ACCOUNT"), shakesui::ActionAccount);
    return;
  }

  switch (parser->finish()) {
    case shakes::Outcome::Ok:
      break;
    case shakes::Outcome::SessionExpired:
      session_[0] = '\0';
      saveConfig();
      showNotice(toybox::localize("SIGNED OUT"), toybox::localize("The character was used on another device."),
                 toybox::localize("ACCOUNT"), shakesui::ActionAccount);
      return;
    case shakes::Outcome::WrongPassword:
      showNotice(toybox::localize("WRONG PASSWORD"), toybox::localize("The server rejected the password."),
                 toybox::localize("ACCOUNT"), shakesui::ActionAccount);
      return;
    case shakes::Outcome::UnknownPlayer:
      showNotice(toybox::localize("UNKNOWN CHARACTER"), toybox::localize("The server does not know this name."),
                 toybox::localize("ACCOUNT"), shakesui::ActionAccount);
      return;
    case shakes::Outcome::ServerError:
      showNotice(toybox::localize("SERVER SAYS NO"), parser->error(), toybox::localize("ACCOUNT"),
                 shakesui::ActionAccount);
      return;
    case shakes::Outcome::BadResponse:
      showNotice(toybox::localize("NO ANSWER"), toybox::localize("That was not a game server. Check the address."),
                 toybox::localize("ACCOUNT"), shakesui::ActionAccount);
      return;
  }

  if (request == Request::Login) {
    if (strlen(parser->session()) != shakes::kSessionLen) {
      showNotice(toybox::localize("NO ANSWER"), toybox::localize("That was not a game server. Check the address."),
                 toybox::localize("ACCOUNT"), shakesui::ActionAccount);
      return;
    }
    snprintf(session_, sizeof(session_), "%s", parser->session());
    saveConfig();
  }
  incoming->size = sizeof(shakes::Snapshot);
  incoming->fetchedAt = deviceClock();
  snprintf(incoming->name, sizeof(incoming->name), "%s", parser->name()[0] != '\0' ? parser->name() : user_);
  // Die Gilde schickt der Server nicht bei jedem Abruf mit.
  const char* guild = parser->guild()[0] != '\0'               ? parser->guild()
                      : hasData_ && incoming->save.at(435) > 0 ? snapshot_->guild
                                                               : "";
  snprintf(incoming->guild, sizeof(incoming->guild), "%s", guild);
  snapshot_ = std::move(incoming);
  saveSnapshot();
  hasData_ = true;
  fetchedThisBoot_ = true;
  fetchedMillis_ = millis();
  view_ = View::Pages;
  shownMinutes_ = minuteSignature();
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
  // Von Konto und Meldungen zurück zum Stand, von einer Unterseite zur Übersicht.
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
      shakesui::buildPageScreen(screen, model);
      break;
    }
  }

  interactionsReady_ = true;
  toybox::reportOverflow(interactions_, "S&F");
  renderer.displayBuffer();
}
