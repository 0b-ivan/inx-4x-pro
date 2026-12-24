#pragma once
#include <Memory.h>

#include <memory>

#include "../../activities/Activity.h"
#include "../../util/ButtonNavigator.h"

class DeviceInfoActivity final : public Activity {
 public:
  explicit DeviceInfoActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("DeviceInfo", renderer, mappedInput) {}

  static std::unique_ptr<Activity> create(GfxRenderer& r, MappedInputManager& m) {
    return makeUniqueNoThrow<DeviceInfoActivity>(r, m);
  }

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  ButtonNavigator buttonNavigator;
  int scrollOffset = 0;
  // 9 Gerätezeilen und je zwei für die letzten vier Starts.
  static constexpr int MAX_LINES = 18;
};
