#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "activities/UiListActivity.h"

#ifndef DICT_MANIFEST_URL
// Katalog und Dateien liegen als Anhänge eines Vorab-Releases, damit weder
// releases/latest (OTA) noch die Nightlies davon berührt werden. Erzeugt von
// tools_local/woerterbuch/build.py.
#define DICT_MANIFEST_URL "https://github.com/0b-ivan/inx-4x-pro/releases/download/woerterbuecher/dictionaries.json"
#endif

// Wörterbücher per WLAN nach /dictionaries laden, aktualisieren und löschen.
class DictionaryDownloadActivity final : public UiListActivity {
 public:
  explicit DictionaryDownloadActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return state_ != WIFI_SELECTION && state_ != LIST; }
  bool skipLoopDelay() override { return true; }

 private:
  enum State { WIFI_SELECTION, LOADING, LIST, DOWNLOADING, COMPLETE, ERROR };

  struct CatalogFile {
    std::string name;
    size_t size = 0;
    uint32_t crc32 = 0;
  };

  struct CatalogEntry {
    std::string name;  // Ordner unter /dictionaries
    std::string title;
    std::string subtitle;  // Größe und Lizenz
    std::vector<CatalogFile> files;
    size_t totalSize = 0;
    bool installed = false;
    bool hasUpdate = false;
  };

  State state_ = WIFI_SELECTION;
  std::string baseUrl_;
  std::vector<CatalogEntry> entries_;
  std::vector<freeink::ui::ListItem> rowItems_;

  int activeEntry_ = 0;
  size_t currentFile_ = 0;
  size_t fileProgress_ = 0;
  size_t fileTotal_ = 0;
  const char* errorMessage_ = "";
  bool cancelRequested_ = false;
  bool goHomeRequested_ = false;

  int listCount() const override { return static_cast<int>(entries_.size()); }
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  bool handleCustomInput() override;

  void onWifiSelectionComplete(bool success);
  bool loadCatalog();
  void download(int index);
  void fail(const char* message);
  void showList();
  void confirmDelete(int index);
  static void refreshState(CatalogEntry& entry);
};
