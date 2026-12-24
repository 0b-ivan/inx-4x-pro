#include "DictionaryDownloadActivity.h"

#include <ArduinoJson.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <WiFi.h>
#include <esp_rom_crc.h>

#include <algorithm>
#include <cstdio>
#include <memory>

#include "CrossPointSettings.h"
#include "DevMode.h"
#include "MappedInputManager.h"
#include "SilentRestart.h"
#include "activities/network/WifiSelectionActivity.h"
#include "activities/util/ConfirmationActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "network/HttpDownloader.h"
#include "util/DictCatalog.h"

namespace fui = freeink::ui;

namespace {
constexpr const char* DICT_ROOT = "/dictionaries";
constexpr const char* CATALOG_TMP = "/dictionaries.tmp";

std::string folderPath(const std::string& name) { return std::string(DICT_ROOT) + "/" + name; }
// Die Wörterbuchsuche überspringt Ordner mit Punkt, ein halber Download taucht
// also nie in der Auswahl auf.
std::string stagingPath(const std::string& name) { return std::string(DICT_ROOT) + "/.neu-" + name; }

std::string formatSize(const size_t bytes) {
  char buf[24];
  if (bytes >= 1024 * 1024) {
    snprintf(buf, sizeof(buf), "%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
  } else {
    snprintf(buf, sizeof(buf), "%u KB", static_cast<unsigned>((bytes + 1023) / 1024));
  }
  return buf;
}

bool fileCrc32(const char* path, uint32_t& outCrc) {
  HalFile f;
  if (!Storage.openFileForRead("DCAT", path, f)) return false;
  uint8_t buf[256];
  uint32_t crc = 0;
  while (f.available()) {
    const int n = f.read(buf, sizeof(buf));
    if (n <= 0) return false;
    crc = esp_rom_crc32_le(crc, buf, static_cast<uint32_t>(n));
  }
  outCrc = crc;
  return true;
}
}  // namespace

DictionaryDownloadActivity::DictionaryDownloadActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : UiListActivity("DictionaryDownload", renderer, mappedInput) {}

void DictionaryDownloadActivity::onEnter() {
  UiListActivity::onEnter();
  WiFi.mode(WIFI_STA);
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this](const ActivityResult& result) { onWifiSelectionComplete(!result.isCancelled); });
}

void DictionaryDownloadActivity::onExit() {
  Activity::onExit();
  // Wie beim Schriften-Download: WLAN räumt nur ein Neustart sauber ab, außer
  // der Entwicklermodus hält das Funkteil.
  if (WiFi.getMode() != WIFI_MODE_NULL && !devmode::holdsRadio()) {
    WiFi.disconnect(false);
    delay(30);
    silentRestart();
  }
}

void DictionaryDownloadActivity::onWifiSelectionComplete(const bool success) {
  if (!success) {
    finish();
    return;
  }
  {
    RenderLock lock(*this);
    state_ = LOADING;
  }
  requestUpdateAndWait();

  if (!loadCatalog()) {
    fail(tr(STR_DICT_LIST_FAILED));
    return;
  }
  showList();
  nav.selected = 0;
}

void DictionaryDownloadActivity::showList() {
  {
    RenderLock lock(*this);
    state_ = LIST;
  }
  requestUpdate();
}

void DictionaryDownloadActivity::fail(const char* message) {
  {
    RenderLock lock(*this);
    state_ = ERROR;
    errorMessage_ = message;
  }
  requestUpdate();
}

bool DictionaryDownloadActivity::loadCatalog() {
  // Über eine Datei, damit TLS-Puffer und JSON-Text nicht gleichzeitig im RAM liegen.
  if (HttpDownloader::downloadToFile(DICT_MANIFEST_URL, CATALOG_TMP, nullptr) != HttpDownloader::OK) {
    LOG_ERR("DCAT", "Katalog nicht ladbar: %s", DICT_MANIFEST_URL);
    Storage.remove(CATALOG_TMP);
    return false;
  }

  JsonDocument doc;
  {
    HalFile file;
    if (!Storage.openFileForRead("DCAT", CATALOG_TMP, file)) return false;
    const DeserializationError err = deserializeJson(doc, file);
    if (err) LOG_ERR("DCAT", "Katalog unlesbar: %s", err.c_str());
  }
  Storage.remove(CATALOG_TMP);

  if ((doc["version"] | 0) != DictCatalog::MANIFEST_VERSION) return false;
  baseUrl_ = doc["baseUrl"] | "";

  const JsonArray list = doc["dictionaries"].as<JsonArray>();
  entries_.clear();
  entries_.reserve(list.size());
  for (const JsonObject item : list) {
    CatalogEntry entry;
    entry.name = item["name"] | "";
    entry.title = item["title"] | entry.name.c_str();
    if (!DictCatalog::safeName(entry.name.c_str())) continue;

    bool valid = true;
    // „indexFiles“ sind fertige Sprungtabellen, sonst baut sie das Gerät beim ersten Nachschlagen.
    const auto addFile = [&entry, &valid](const JsonObject fileItem) {
      CatalogFile file;
      file.name = fileItem["name"] | "";
      file.size = fileItem["size"] | 0;
      file.crc32 = fileItem["crc32"] | 0u;
      if (!DictCatalog::allowedFile(file.name.c_str()) || !fileItem["crc32"].is<uint32_t>()) {
        LOG_ERR("DCAT", "Ungültiger Eintrag in %s: %s", entry.name.c_str(), file.name.c_str());
        valid = false;
        return;
      }
      entry.totalSize += file.size;
      entry.files.push_back(std::move(file));
    };
    for (const JsonObject fileItem : item["files"].as<JsonArray>()) addFile(fileItem);
    const size_t dataFiles = entry.files.size();
    for (const JsonObject fileItem : item["indexFiles"].as<JsonArray>()) addFile(fileItem);
    if (!valid || dataFiles == 0) continue;

    entry.subtitle = formatSize(entry.totalSize);
    const char* license = item["license"] | "";
    if (license[0] != '\0') entry.subtitle += std::string(", ") + license;
    refreshState(entry);
    entries_.push_back(std::move(entry));
  }
  return !entries_.empty();
}

// Abweichende Dateigröße heißt: auf dem Server liegt ein neuerer Stand.
void DictionaryDownloadActivity::refreshState(CatalogEntry& entry) {
  const std::string folder = folderPath(entry.name);
  entry.installed = Storage.exists(folder.c_str());
  entry.hasUpdate = false;
  if (!entry.installed) return;
  for (const auto& file : entry.files) {
    HalFile f;
    if (!Storage.openFileForRead("DCAT", (folder + "/" + file.name).c_str(), f) || f.fileSize() != file.size) {
      entry.hasUpdate = true;
      return;
    }
  }
}

void DictionaryDownloadActivity::activateIndex(const int index) {
  if (state_ != LIST || index < 0 || index >= listCount()) return;
  nav.selected = index;
  app.clearTapFlash();
  if (entries_[index].installed && !entries_[index].hasUpdate) {
    confirmDelete(index);
  } else {
    download(index);
  }
}

void DictionaryDownloadActivity::confirmDelete(const int index) {
  activeEntry_ = index;
  startActivityForResult(
      std::make_unique<ConfirmationActivity>(renderer, mappedInput, tr(STR_DELETE), entries_[index].title),
      [this](const ActivityResult& result) {
        if (!result.isCancelled) {
          auto& entry = entries_[activeEntry_];
          if (!Storage.removeDir(folderPath(entry.name).c_str())) LOG_ERR("DCAT", "Löschen: %s", entry.name.c_str());
          refreshState(entry);
        }
        requestUpdate();
      });
}

void DictionaryDownloadActivity::download(const int index) {
  CatalogEntry& entry = entries_[index];
  {
    RenderLock lock(*this);
    state_ = DOWNLOADING;
    activeEntry_ = index;
    currentFile_ = 0;
    fileProgress_ = 0;
    fileTotal_ = 0;
    cancelRequested_ = false;
    goHomeRequested_ = false;
  }
  requestUpdateAndWait();

  const std::string staging = stagingPath(entry.name);
  Storage.mkdir(DICT_ROOT);
  if (Storage.exists(staging.c_str())) Storage.removeDir(staging.c_str());

  uint64_t freeBytes = 0;
  if (Storage.freeBytes(freeBytes) && freeBytes < entry.totalSize) {
    fail(tr(STR_DICT_NO_SPACE));
    return;
  }
  if (!Storage.mkdir(staging.c_str())) {
    fail(tr(STR_DICT_WRITE_FAILED));
    return;
  }

  for (size_t i = 0; i < entry.files.size(); i++) {
    const CatalogFile& file = entry.files[i];
    {
      RenderLock lock(*this);
      currentFile_ = i;
      fileProgress_ = 0;
      fileTotal_ = file.size;
    }
    requestUpdateAndWait();

    const std::string dest = staging + "/" + file.name;
    int shownPercent = 0;
    const auto result = HttpDownloader::downloadToFile(
        baseUrl_ + file.name, dest,
        [this, &shownPercent](const size_t done, const size_t total) {
          fileProgress_ = done;
          fileTotal_ = total;
          mappedInput.update();
          if (mappedInput.isPressed(MappedInputManager::Button::Back) ||
              mappedInput.wasPressed(MappedInputManager::Button::Back)) {
            cancelRequested_ = true;
          }
          if (mappedInput.wasHomeGesture()) {
            cancelRequested_ = true;
            goHomeRequested_ = true;
          }
          // Große Dateien: nur alle 5 % neu zeichnen, sonst bremst das Display.
          const int percent = total > 0 ? static_cast<int>(static_cast<uint64_t>(done) * 100 / total) : 0;
          if (percent >= shownPercent + 5) {
            shownPercent = percent;
            requestUpdate(true);
          }
        },
        &cancelRequested_);

    if (result == HttpDownloader::ABORTED) {
      Storage.removeDir(staging.c_str());
      if (goHomeRequested_) {
        onGoHome();
        return;
      }
      showList();
      return;
    }

    uint32_t crc = 0;
    if (result != HttpDownloader::OK || !fileCrc32(dest.c_str(), crc) || crc != file.crc32) {
      LOG_ERR("DCAT", "Fehler bei %s (Ergebnis %d, CRC %08x statt %08x)", file.name.c_str(), static_cast<int>(result),
              static_cast<unsigned>(crc), static_cast<unsigned>(file.crc32));
      Storage.removeDir(staging.c_str());
      fail(tr(STR_DOWNLOAD_FAILED));
      return;
    }
  }

  // Erst jetzt den alten Stand ersetzen: bis hierher bleibt er benutzbar.
  const std::string folder = folderPath(entry.name);
  if (Storage.exists(folder.c_str())) Storage.removeDir(folder.c_str());
  if (!Storage.rename(staging.c_str(), folder.c_str())) {
    Storage.removeDir(staging.c_str());
    refreshState(entry);
    fail(tr(STR_DICT_WRITE_FAILED));
    return;
  }
  refreshState(entry);

  // Das erste geladene Wörterbuch ist gleich das aktive.
  if (SETTINGS.dictionaryName[0] == '\0') {
    snprintf(SETTINGS.dictionaryName, sizeof(SETTINGS.dictionaryName), "%s", entry.name.c_str());
    SETTINGS.saveToFile();
  }

  {
    RenderLock lock(*this);
    state_ = COMPLETE;
  }
  requestUpdate();
}

bool DictionaryDownloadActivity::handleCustomInput() {
  if (state_ == LIST) return false;

  int x = 0;
  int y = 0;
  const bool back = mappedInput.wasPressed(MappedInputManager::Button::Back);
  const bool ok = mappedInput.wasPressed(MappedInputManager::Button::Confirm) || mappedInput.wasScreenTapped(x, y);
  if (state_ == COMPLETE && (back || ok)) {
    showList();
  } else if (state_ == ERROR && (back || ok)) {
    // Ohne Katalog gibt es nichts, wohin man zurück könnte.
    if (entries_.empty()) {
      finish();
    } else {
      showList();
    }
  }
  return true;
}

void DictionaryDownloadActivity::buildScreen(UiScreen& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMarginAbsolute(fui::Insets{static_cast<int16_t>(metrics.topPadding + metrics.headerHeight), 0,
                                              static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));

  rowItems_.clear();
  rowItems_.reserve(entries_.size());
  for (size_t i = 0; i < entries_.size(); i++) {
    const CatalogEntry& entry = entries_[i];
    fui::ListItem item;
    item.label = entry.title.c_str();
    item.subtitle = entry.subtitle.c_str();
    if (entry.hasUpdate) {
      item.value = tr(STR_UPDATE_AVAILABLE);
    } else if (entry.installed) {
      item.value = tr(STR_INSTALLED);
    }
    item.actionValue = static_cast<int16_t>(i);
    rowItems_.push_back(item);
  }

  fui::ListProps props;
  props.items = rowItems_.data();
  props.count = static_cast<uint16_t>(rowItems_.size());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  props.valueInset = 8;
  syncListViewport(screen, props, /*hasSubtitle=*/true);
  screen.list(props);
}

void DictionaryDownloadActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto pageWidth = renderer.getScreenWidth();
  const auto pageHeight = renderer.getScreenHeight();

  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, tr(STR_DICT_DOWNLOADS));

  const auto lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const auto centerY = (pageHeight - lineHeight) / 2;
  const char* backLabel = tr(STR_BACK);
  const char* confirmLabel = "";

  if (state_ == LOADING) {
    renderer.drawCenteredText(UI_10_FONT_ID, centerY, tr(STR_DICT_LOADING_LIST));
  } else if (state_ == LIST) {
    renderUi();
    if (nav.selected >= 0 && nav.selected < listCount()) {
      const CatalogEntry& entry = entries_[nav.selected];
      confirmLabel = entry.hasUpdate ? tr(STR_UPDATE) : entry.installed ? tr(STR_DELETE) : tr(STR_DOWNLOAD);
    }
  } else if (state_ == DOWNLOADING) {
    const CatalogEntry& entry = entries_[activeEntry_];
    char status[96];
    snprintf(status, sizeof(status), "%s (%u/%u)", tr(STR_DOWNLOADING), static_cast<unsigned>(currentFile_ + 1),
             static_cast<unsigned>(entry.files.size()));
    renderer.drawCenteredText(UI_10_FONT_ID, centerY - 2 * lineHeight, entry.title.c_str(), true, EpdFontFamily::BOLD);
    renderer.drawCenteredText(UI_10_FONT_ID, centerY - lineHeight, status);
    const int percent = fileTotal_ > 0 ? static_cast<int>(static_cast<uint64_t>(fileProgress_) * 100 / fileTotal_) : 0;
    GUI.drawProgressBar(renderer,
                        Rect{metrics.contentSidePadding, centerY + metrics.verticalSpacing,
                             pageWidth - metrics.contentSidePadding * 2, metrics.progressBarHeight},
                        std::min(percent, 100), 100);
    backLabel = tr(STR_CANCEL);
  } else if (state_ == COMPLETE) {
    renderer.drawCenteredText(UI_10_FONT_ID, centerY, tr(STR_DICT_INSTALLED), true, EpdFontFamily::BOLD);
  } else if (state_ == ERROR) {
    renderer.drawCenteredText(UI_10_FONT_ID, centerY, errorMessage_, true, EpdFontFamily::BOLD);
  }

  if (state_ != LOADING) {
    const auto labels = mappedInput.mapLabels(backLabel, confirmLabel, "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  }
  renderer.displayBuffer();
}
