#pragma once

// Ein Bereich des Geräts (Spiele oder Apps): eine Übersicht mit „zuletzt
// benutzt“ und Kategorien, darunter je Kategorie eine Liste in Seiten.

#include <Icon.h>

#include <memory>

#include "../activities/Activity.h"

class ShelfFolderActivity final : public Activity {
 public:
  ShelfFolderActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, int folderIndex, int category)
      : Activity("ShelfFolder", renderer, mappedInput), folder(folderIndex), category(category) {}
  ~ShelfFolderActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput, int folderIndex,
                                          int category);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class Kind : uint8_t { Item, Category, Player };

  // Eine antippbare Zeile, so wie zuletzt gezeichnet.
  struct Row {
    int16_t top;
    Kind kind;
    int16_t index;  // Item- oder Kategorie-Index
  };

  static constexpr int kMaxRows = 14;

  void addRow(int y, Kind kind, int index, const char* label, const freeink::Icon* icon, int count);
  int drawSection(int y, const char* title) const;
  void drawCard(int y, int rowCount) const;
  void drawOverview(int y);
  void drawCategory(int y);
  int itemsInCategory() const;
  void showCategory(int next);
  void showPage(int next);

  const int folder;
  int category;  // -1: Übersicht
  int page = 0;
  int rowsPerPage = 1;
  Row rows[kMaxRows] = {};
  int rowCount = 0;
};
