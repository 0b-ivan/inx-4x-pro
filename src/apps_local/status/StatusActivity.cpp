#include "StatusActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Memory.h>
#include <WiFi.h>

#include <cstdio>
#include <ctime>

#include "CrossPointSettings.h"
#include "DevMode.h"
#include "MappedInputManager.h"
#include "SilentRestart.h"
#include "StatusStore.h"
#include "StatusSync.h"
#include "activities/network/WifiSelectionActivity.h"
#include "apps_local/Shelf.h"
#include "apps_local/rss/RssTime.h"
#include "components/UITheme.h"

namespace {

constexpr unsigned long kRefreshMs = 60000;

std::string clockText() {
  const time_t now = time(nullptr);
  const time_t local = now + rsstime::offsetSeconds(SETTINGS.clockUtcOffsetQ);
  tm parts{};
  gmtime_r(&local, &parts);
  char buffer[8];
  snprintf(buffer, sizeof(buffer), "%02d:%02d", parts.tm_hour, parts.tm_min);
  return buffer;
}

const char* stateText(const svcstatus::State state) {
  switch (state) {
    case svcstatus::State::Nominal:
      return tr(STR_STATUS_NOMINAL);
    case svcstatus::State::Error:
      return tr(STR_STATUS_ERROR);
    default:
      return tr(STR_STATUS_UNKNOWN);
  }
}

std::string detailText(const svcstatus::Service& service) {
  if (service.state != svcstatus::State::Error || service.httpStatus < 0) return {};
  if (service.httpStatus == 0) return tr(STR_STATUS_NO_ANSWER);
  return "HTTP " + std::to_string(service.httpStatus);
}

}  // namespace

std::unique_ptr<Activity> StatusActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<StatusActivity>(renderer, mappedInput);
}

void StatusActivity::onEnter() {
  UiListActivity::onEnter();
  STATUS_CONFIG.loadFromFile();
  services_.clear();
  summary_ = STATUS_CONFIG.targets.empty() ? tr(STR_STATUS_SETUP) : "";
  lastFetchMs_ = 0;
  rebuildRows();
  if (!STATUS_CONFIG.targets.empty()) beginFetch();
}

void StatusActivity::onExit() {
  std::vector<svcstatus::Service>().swap(services_);
  if (usedWifi_ && WiFi.getMode() != WIFI_MODE_NULL && !devmode::holdsRadio()) {
    WiFi.disconnect(false);
    delay(30);
    silentRestart();
  }
  Activity::onExit();
}

int StatusActivity::listCount() const { return static_cast<int>(rows_.size()); }

const char* StatusActivity::headerTitle() const { return "Status"; }

void StatusActivity::onBackButton() { shelf::leave(renderer, mappedInput); }

void StatusActivity::rebuildRows() {
  // Der Render-Task liest die Zeilen, während er baut.
  RenderLock lock(*this);
  details_.assign(services_.size(), {});
  rows_.clear();
  rows_.reserve(services_.size() + 1);

  freeink::ui::ListItem action;
  action.label = STATUS_CONFIG.targets.empty() ? tr(STR_BACK) : tr(STR_STATUS_REFRESH);
  action.subtitle = summary_.empty() ? nullptr : summary_.c_str();
  action.actionValue = 0;
  rows_.push_back(action);

  for (size_t i = 0; i < services_.size(); ++i) {
    details_[i] = detailText(services_[i]);
    freeink::ui::ListItem row;
    row.label = services_[i].name.c_str();
    row.subtitle = details_[i].empty() ? nullptr : details_[i].c_str();
    row.value = stateText(services_[i].state);
    row.actionValue = static_cast<int16_t>(i + 1);
    rows_.push_back(row);
  }
}

void StatusActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMargin(
      freeink::ui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing), 0,
                          static_cast<int16_t>(metrics.buttonHintsHeight + metrics.verticalSpacing), 0});
  freeink::ui::ListProps props;
  props.items = rows_.data();
  props.count = static_cast<uint16_t>(rows_.size());
  props.action = ACTION_ROW;
  syncListViewport(screen, props, true);
  screen.list(props);
}

void StatusActivity::activateIndex(const int index) {
  app.clearTapFlash();
  if (index != 0) return;
  if (STATUS_CONFIG.targets.empty())
    onBackButton();
  else
    beginFetch();
}

bool StatusActivity::handleCustomInput() {
  if (fetchQueued_) {
    fetchQueued_ = false;
    runFetch(true);
    return true;
  }
  // Der Ruhezustand bleibt wie eingestellt: die Abfrage läuft nur, solange das Gerät wach ist.
  if (lastFetchMs_ != 0 && WiFi.status() == WL_CONNECTED && millis() - lastFetchMs_ >= kRefreshMs) {
    runFetch(false);
    return true;
  }
  return false;
}

void StatusActivity::beginFetch() {
  const auto start = [this] {
    fetchQueued_ = true;
    requestUpdate();
  };
  if (WiFi.status() == WL_CONNECTED) {
    start();
    return;
  }
  usedWifi_ = true;
  WiFi.mode(WIFI_STA);
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this, start](const ActivityResult& result) {
                           if (result.isCancelled)
                             requestUpdate();
                           else
                             start();
                         });
}

void StatusActivity::runFetch(const bool announce) {
  if (announce) {
    summary_ = tr(STR_STATUS_FETCHING);
    rebuildRows();
    // Die Meldung muss stehen, bevor der Abruf blockiert.
    requestUpdateAndWait();
  }

  std::vector<svcstatus::Service> fresh;
  fresh.reserve(STATUS_CONFIG.targets.size());
  for (const auto& target : STATUS_CONFIG.targets) svcstatus::check(target, fresh);
  svcstatus::sortByUrgency(fresh);
  lastFetchMs_ = millis();
  if (lastFetchMs_ == 0) lastFetchMs_ = 1;

  const int errors = static_cast<int>(svcstatus::countState(fresh, svcstatus::State::Error));
  const int unknown = static_cast<int>(svcstatus::countState(fresh, svcstatus::State::Unknown));
  char text[64];
  if (errors > 0)
    snprintf(text, sizeof(text), "%s: %d/%d", tr(STR_STATUS_ERROR), errors, static_cast<int>(fresh.size()));
  else if (unknown > 0)
    snprintf(text, sizeof(text), "%s: %d/%d", tr(STR_STATUS_UNKNOWN), unknown, static_cast<int>(fresh.size()));
  else
    snprintf(text, sizeof(text), "%s", tr(STR_STATUS_ALL_NOMINAL));

  {
    RenderLock lock(*this);
    summary_ = std::string(text) + " \xC2\xB7 " + clockText();
    services_.swap(fresh);
  }
  rebuildRows();
  requestUpdate();
}
