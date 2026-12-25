#pragma once

#include <memory>
#include <string>
#include <vector>

#include "NtfyCore.h"
#include "activities/UiListActivity.h"

// ntfy-Posteingang: Zeile 0 ruft ab, darunter die Nachrichten.
class NtfyActivity final : public UiListActivity {
 public:
  NtfyActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : UiListActivity("Ntfy", renderer, mappedInput) {}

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
  void runFetch();
  void rebuildRows();

  bool fetchQueued_ = false;
  bool usedWifi_ = false;
  bool dirty_ = false;
  const char* status_ = nullptr;
  std::vector<std::string> labels_;
  std::vector<std::string> subtitles_;
  std::vector<freeink::ui::ListItem> rows_;
};

// Eine Nachricht im Ganzen, seitenweise.
class NtfyMessageActivity final : public Activity {
 public:
  NtfyMessageActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, ntfy::Message message)
      : Activity("NtfyMessage", renderer, mappedInput), message_(std::move(message)) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void turn(int delta);

  ntfy::Message message_;
  std::vector<std::string> lines_;
  int linesPerPage_ = 1;
  int page_ = 0;
  int pageCount_ = 1;
};
