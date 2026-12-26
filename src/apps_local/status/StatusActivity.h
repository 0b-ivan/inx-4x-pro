#pragma once

#include <memory>
#include <string>
#include <vector>

#include "StatusCore.h"
#include "activities/UiListActivity.h"

// Status der eigenen Dienste: Zeile 0 ruft neu ab, darunter je Dienst eine
// Zeile. Solange die Ansicht offen ist, wird jede Minute neu abgefragt.
class StatusActivity final : public UiListActivity {
 public:
  StatusActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : UiListActivity("Status", renderer, mappedInput) {}

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;

 private:
  int listCount() const override;
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onBackButton() override;
  const char* headerTitle() const override;
  bool handleCustomInput() override;

  void beginFetch();
  void runFetch(bool announce);
  void rebuildRows();

  bool fetchQueued_ = false;
  bool usedWifi_ = false;
  unsigned long lastFetchMs_ = 0;  // 0: noch nie abgefragt
  std::string summary_;
  std::vector<svcstatus::Service> services_;
  std::vector<std::string> details_;
  std::vector<freeink::ui::ListItem> rows_;
};
