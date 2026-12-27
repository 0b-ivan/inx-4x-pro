#pragma once

// Begleiter für den eigenen Shakes-&-Fidget-Server: den Spielstand abrufen und
// auf mehreren Seiten ansehen, auch ohne Netz. Im Spiel ändert er nur eines:
// Er nimmt Tavernenaufträge an, holt sie ab und kauft Bier, jeweils erst nach
// einer Nachfrage und nie von selbst wiederholt.
//
// Mit Geräteschlüssel (gekoppelt) kommt der Stand über den Lesezugang, ohne
// Anmeldung; die braucht es dann nur noch für Aktionen und Gegenstände.
//
// Eine Figur hat nur eine Sitzung. Deshalb meldet die App sich nie von selbst
// an: ohne gültige Sitzung zeigt sie das Konto und wartet auf den Tipp.

#include <memory>

#include "../../activities/Activity.h"
#include "ShakesCore.h"
#include "ShakesDevice.h"
#include "ShakesGear.h"
#include "ShakesScreens.h"

class ShakesActivity final : public Activity {
 public:
  ShakesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput) : Activity("Shakes", renderer, mappedInput) {}

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class View : uint8_t { Account, Busy, Pages, Quest, Beer, Pair, Item, Notice };
  enum class Request : uint8_t { None, Login, Poll, Accept, Collect, Beer, Pair, PairCheck, Stand, Gear, Move };

  void loadConfig();
  void saveConfig() const;
  void loadSnapshot();
  void saveSnapshot() const;
  void forgetSnapshot();
  void loadStand();
  void loadGear();
  // Eine Antwort des Gerätezugangs mit Uhrzeit ablegen und wieder lesen.
  static bool readStored(const char* path, shakes::Stand& out);
  static void writeStored(const char* path, const shakes::Stand& stand);
  void unpair();
  bool paired() const { return key_[0] != '\0' && code_[0] == '\0'; }
  bool canShow() const { return hasData_ || hasStand_; }
  // Lesezugang: koppeln, nachsehen, Stand holen. Bei Fehlern steht die Meldung da.
  void startPairing();
  // quiet: nach einer Aktion, ohne die Meldung der Aktion zu ersetzen.
  void fetchStand(bool quiet);
  void fetchGear(bool quiet);
  void moveItem();
  bool keyedRequest(const char* url, const char* body, shakes::Stand& out);
  void showKeyedError(const shakes::Stand& reply, int status);
  void adoptGear(std::unique_ptr<shakes::Stand> incoming);
  void showPageData(toybox::Screen& screen);
  void showPage(shakesui::Page page);
  void startRequest(Request request);
  void queueRequest(Request request);
  void runRequest();
  // Ein Abruf oder eine Aktion. Bei einem Fehler steht schon die Meldung da.
  // action: die Anfrage ändert etwas, eine fehlende Antwort heißt "unklar".
  std::unique_ptr<shakes::Snapshot> exchange(const char* url, int64_t* winner, bool login = false, bool action = false);
  void adopt(std::unique_ptr<shakes::Snapshot> incoming);
  void acceptQuest();
  void collectQuest();
  void buyBeer();
  void showUnclear();
  // Meldung mit OK zurück zum Stand.
  void showResult(const char* headline, const char* detail);
  void showNotice(const char* headline, const char* detail, const char* actionLabel = nullptr,
                  freeink::ui::ActionId action = freeink::ui::NO_ACTION);
  void editField(freeink::ui::ActionId field);
  void handleAction(freeink::ui::ActionId action, int value);
  void goBack();
  // Sekunden seit dem Abruf, -1 wenn unbekannt.
  int64_t age() const;
  int64_t serverNow() const;
  int64_t standAge() const;
  int64_t gearAge() const;
  int64_t standNow() const;
  uint32_t minuteSignature() const;

  View view_ = View::Account;
  Request queued_ = Request::None;

  char server_[shakes::kServerCap] = {};
  char user_[shakes::kNameCap] = {};
  char password_[shakes::kPasswordCap] = {};
  char session_[shakes::kSessionLen + 1] = {};
  char key_[shakes::kKeyLen + 1] = {};
  char code_[shakes::kCodeLen + 1] = {};  // gesetzt, solange die Kopplung offen ist
  bool pairPending_ = false;

  std::unique_ptr<shakes::Snapshot> snapshot_;
  std::unique_ptr<shakesui::PageData> page_;
  shakesui::Page current_ = shakesui::Page::Now;
  int quest_ = 0;       // gewähltes Angebot, 1 bis 3
  int item_ = 0;        // gewählter Gegenstand, 1 bis 15
  int64_t itemId_ = 0;  // und seine Nummer im Spiel
  bool force_ = false;  // trotz vollem Rucksack
  bool hasData_ = false;
  std::unique_ptr<shakes::Stand> stand_;
  bool hasStand_ = false;
  bool standThisBoot_ = false;
  unsigned long standMillis_ = 0;
  std::unique_ptr<shakes::Stand> gear_;  // Ausrüstung und Rucksack
  bool hasGear_ = false;
  bool gearThisBoot_ = false;
  unsigned long gearMillis_ = 0;
  bool fetchedThisBoot_ = false;
  unsigned long fetchedMillis_ = 0;
  unsigned long checkedAt_ = 0;
  uint32_t shownMinutes_ = 0;

  char noticeHead_[48] = {};
  char noticeBody_[192] = {};
  const char* noticeAction_ = nullptr;
  freeink::ui::ActionId noticeActionId_ = freeink::ui::NO_ACTION;

  toybox::Interactions interactions_{};
  bool interactionsReady_ = false;
};
