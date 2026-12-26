#pragma once

// Begleiter für den eigenen Shakes-&-Fidget-Server: den Spielstand abrufen und
// auf mehreren Seiten ansehen, auch ohne Netz. Ändert im Spiel nichts.
//
// Eine Figur hat nur eine Sitzung. Deshalb meldet die App sich nie von selbst
// an: ohne gültige Sitzung zeigt sie das Konto und wartet auf den Tipp.

#include <memory>

#include "../../activities/Activity.h"
#include "ShakesCore.h"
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
  enum class View : uint8_t { Account, Busy, Pages, Notice };
  enum class Request : uint8_t { None, Login, Poll };

  void loadConfig();
  void saveConfig() const;
  void loadSnapshot();
  void saveSnapshot() const;
  void forgetSnapshot();
  void showPage(shakesui::Page page);
  void startRequest(Request request);
  void queueRequest(Request request);
  void runRequest();
  void showNotice(const char* headline, const char* detail, const char* actionLabel = nullptr,
                  freeink::ui::ActionId action = freeink::ui::NO_ACTION);
  void editField(freeink::ui::ActionId field);
  void handleAction(freeink::ui::ActionId action, int value);
  void goBack();
  // Sekunden seit dem Abruf, -1 wenn unbekannt.
  int64_t age() const;
  int64_t serverNow() const;
  uint32_t minuteSignature() const;

  View view_ = View::Account;
  Request queued_ = Request::None;

  char server_[shakes::kServerCap] = {};
  char user_[shakes::kNameCap] = {};
  char password_[shakes::kPasswordCap] = {};
  char session_[shakes::kSessionLen + 1] = {};

  std::unique_ptr<shakes::Snapshot> snapshot_;
  std::unique_ptr<shakesui::PageData> page_;
  shakesui::Page current_ = shakesui::Page::Now;
  bool hasData_ = false;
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
