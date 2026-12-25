#include "NtfyActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <WiFi.h>

#include <algorithm>
#include <cstdio>
#include <ctime>

#include "CrossPointSettings.h"
#include "DevMode.h"
#include "MappedInputManager.h"
#include "NtfyStore.h"
#include "NtfySync.h"
#include "SilentRestart.h"
#include "activities/network/WifiSelectionActivity.h"
#include "apps_local/Shelf.h"
#include "apps_local/rss/RssTime.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace {

constexpr int kMaxPages = 50;
constexpr int kPriorityHigh = 4;

std::string formatTime(const uint32_t epoch) {
  const time_t local = static_cast<time_t>(epoch) + rsstime::offsetSeconds(SETTINGS.clockUtcOffsetQ);
  tm parts{};
  gmtime_r(&local, &parts);
  char buffer[20];
  snprintf(buffer, sizeof(buffer), "%02d.%02d. %02d:%02d", parts.tm_mday, parts.tm_mon + 1, parts.tm_hour,
           parts.tm_min);
  return buffer;
}

std::string headline(const ntfy::Message& message) {
  std::string text = message.title.empty() ? message.body : message.title;
  std::replace(text.begin(), text.end(), '\n', ' ');
  return text;
}

}  // namespace

std::unique_ptr<Activity> NtfyActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<NtfyActivity>(renderer, mappedInput);
}

void NtfyActivity::onEnter() {
  UiListActivity::onEnter();
  NTFY_CONFIG.loadFromFile();
  NTFY_INBOX.loadFromFile();
  status_ = nullptr;
  if (NTFY_CONFIG.configured()) {
    NTFY_INBOX.bind(NTFY_CONFIG);
  } else {
    status_ = tr(STR_NTFY_SETUP);
  }
  rebuildRows();
  if (NTFY_CONFIG.configured()) beginFetch();
}

void NtfyActivity::onExit() {
  if (dirty_) NTFY_INBOX.saveToFile();
  std::vector<ntfy::Message>().swap(NTFY_INBOX.messages);
  if (usedWifi_ && WiFi.getMode() != WIFI_MODE_NULL && !devmode::holdsRadio()) {
    WiFi.disconnect(false);
    delay(30);
    silentRestart();
  }
  Activity::onExit();
}

int NtfyActivity::listCount() const { return static_cast<int>(rows_.size()); }

const char* NtfyActivity::headerTitle() const { return "ntfy"; }

void NtfyActivity::onBackButton() { shelf::leave(renderer, mappedInput); }

void NtfyActivity::rebuildRows() {
  // Der Render-Task liest die Zeilen, während er baut.
  RenderLock lock(*this);
  const auto& messages = NTFY_INBOX.messages;
  const size_t count = NTFY_CONFIG.configured() ? messages.size() : 0;
  labels_.assign(count, {});
  subtitles_.assign(count, {});
  rows_.clear();
  rows_.reserve(count + 1);

  freeink::ui::ListItem action;
  action.label = NTFY_CONFIG.configured() ? tr(STR_NTFY_FETCH) : tr(STR_BACK);
  action.subtitle = status_;
  action.actionValue = 0;
  rows_.push_back(action);

  for (size_t i = 0; i < count; ++i) {
    const auto& message = messages[i];
    labels_[i] = message.read ? "" : "\xE2\x80\xA2 ";
    if (message.priority >= kPriorityHigh) labels_[i] += "! ";
    labels_[i] += headline(message);
    subtitles_[i] = message.topic + " \xC2\xB7 " + formatTime(message.time);

    freeink::ui::ListItem row;
    row.label = labels_[i].c_str();
    row.subtitle = subtitles_[i].c_str();
    row.actionValue = static_cast<int16_t>(i + 1);
    rows_.push_back(row);
  }
}

void NtfyActivity::buildScreen(UiScreen& screen) {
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

void NtfyActivity::activateIndex(const int index) {
  app.clearTapFlash();
  if (index == 0) {
    if (NTFY_CONFIG.configured())
      beginFetch();
    else
      onBackButton();
    return;
  }
  const size_t position = static_cast<size_t>(index - 1);
  if (position >= NTFY_INBOX.messages.size()) return;
  auto& message = NTFY_INBOX.messages[position];
  if (!message.read) {
    message.read = true;
    dirty_ = true;
  }
  auto detail = makeUniqueNoThrow<NtfyMessageActivity>(renderer, mappedInput, message);
  if (!detail) {
    LOG_ERR("NTFY", "OOM: NtfyMessageActivity");
    return;
  }
  startActivityForResult(std::move(detail), [this](const ActivityResult&) {
    rebuildRows();
    requestUpdate();
  });
}

bool NtfyActivity::handleCustomInput() {
  if (!fetchQueued_) return false;
  fetchQueued_ = false;
  runFetch();
  return true;
}

void NtfyActivity::beginFetch() {
  const auto start = [this] {
    status_ = tr(STR_NTFY_FETCHING);
    rebuildRows();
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

void NtfyActivity::runFetch() {
  // Die Meldung "Wird abgerufen" muss stehen, bevor der Abruf blockiert.
  requestUpdateAndWait();
  const auto result = ntfy::fetch(NTFY_CONFIG.server, NTFY_CONFIG.topics, NTFY_CONFIG.token, NTFY_INBOX.since);
  if (result.ok) {
    {
      RenderLock lock(*this);
      // Von alt nach neu, damit bei voller Liste die neuesten bleiben.
      for (auto it = result.messages.rbegin(); it != result.messages.rend(); ++it) {
        ntfy::insert(NTFY_INBOX.messages, *it);
      }
      if (!result.lastId.empty()) NTFY_INBOX.since = result.lastId;
    }
    if (!result.messages.empty()) dirty_ = !NTFY_INBOX.saveToFile();
    status_ = ntfy::unreadCount(NTFY_INBOX.messages) > 0 ? tr(STR_NTFY_UNREAD) : tr(STR_NTFY_NOTHING_NEW);
  } else if (result.status == 401 || result.status == 403) {
    status_ = tr(STR_NTFY_DENIED);
  } else if (result.status == 429) {
    status_ = tr(STR_NTFY_RATE_LIMIT);
  } else {
    status_ = tr(STR_NTFY_UNREACHABLE);
  }
  rebuildRows();
  requestUpdate();
}

void NtfyMessageActivity::onEnter() {
  Activity::onEnter();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int width = renderer.getScreenWidth() - 2 * metrics.contentSidePadding;
  lines_.clear();

  const auto append = [this, width](const std::string& text, const EpdFontFamily::Style style) {
    size_t start = 0;
    while (start <= text.size()) {
      size_t end = text.find('\n', start);
      if (end == std::string::npos) end = text.size();
      const auto wrapped =
          renderer.wrappedText(UI_12_FONT_ID, text.substr(start, end - start).c_str(), width, kMaxPages * 20, style);
      if (wrapped.empty())
        lines_.emplace_back();
      else
        lines_.insert(lines_.end(), wrapped.begin(), wrapped.end());
      start = end + 1;
    }
  };
  if (!message_.title.empty()) {
    append(message_.title, EpdFontFamily::REGULAR);
    lines_.emplace_back();
  }
  append(message_.body, EpdFontFamily::REGULAR);

  const int top = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;
  const int bottom = renderer.getScreenHeight() - metrics.buttonHintsHeight - metrics.verticalSpacing;
  const int lineHeight = renderer.getLineHeight(UI_12_FONT_ID);
  // Eine Zeile Platz für Datum und Seitenzahl.
  linesPerPage_ = std::max(1, (bottom - top) / lineHeight - 2);
  pageCount_ = std::max(1, (static_cast<int>(lines_.size()) + linesPerPage_ - 1) / linesPerPage_);
  page_ = 0;
  requestUpdate();
}

void NtfyMessageActivity::turn(const int delta) {
  const int next = std::clamp(page_ + delta, 0, pageCount_ - 1);
  if (next == page_) return;
  page_ = next;
  requestUpdate();
}

void NtfyMessageActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    finish();
    return;
  }
  const auto swipe = mappedInput.wasSwipe();
  int x = 0, y = 0;
  if (swipe == MappedInputManager::SwipeDir::Up || mappedInput.wasReleased(MappedInputManager::Button::Down)) {
    turn(1);
  } else if (swipe == MappedInputManager::SwipeDir::Down || mappedInput.wasReleased(MappedInputManager::Button::Up)) {
    turn(-1);
  } else if (mappedInput.wasScreenTapped(x, y)) {
    turn(y < renderer.getScreenHeight() / 2 ? -1 : 1);
  }
}

void NtfyMessageActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight},
                 message_.topic.c_str());

  const int lineHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int x = metrics.contentSidePadding;
  int y = metrics.topPadding + metrics.headerHeight + metrics.verticalSpacing;

  char meta[48];
  if (pageCount_ > 1)
    snprintf(meta, sizeof(meta), "%s   %d/%d", formatTime(message_.time).c_str(), page_ + 1, pageCount_);
  else
    snprintf(meta, sizeof(meta), "%s", formatTime(message_.time).c_str());
  renderer.drawText(UI_10_FONT_ID, x, y, meta);
  y += lineHeight * 2;

  const size_t first = static_cast<size_t>(page_ * linesPerPage_);
  for (size_t i = first; i < lines_.size() && i < first + static_cast<size_t>(linesPerPage_); ++i) {
    renderer.drawText(UI_12_FONT_ID, x, y, lines_[i].c_str());
    y += lineHeight;
  }

  const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
