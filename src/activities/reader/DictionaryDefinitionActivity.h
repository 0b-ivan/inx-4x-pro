#pragma once

#include <Epub/Page.h>

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "util/ButtonNavigator.h"

// Paged viewer for one dictionary definition, drawn as a sheet over the page. HTML definitions are laid out
// through the EPUB chapter parser into styled Pages; anything else (plain
// text, or HTML too damaged to parse) is word-wrapped once on entry and each
// page renders spans of the original string, so no per-line copies are held.
class DictionaryDefinitionActivity final : public Activity {
 public:
  // Draws what stays visible around the sheet.
  using Background = void (*)(void*);
  struct Content {
    std::string headword;
    std::string definition;
    bool html = false;
  };
  // Reiter: je Wörterbuch einer. load() füllt `out` und gibt false zurück, wenn
  // das Wörterbuch nichts liefert; `out.definition` nennt dann den Grund.
  struct Tabs {
    std::vector<std::string> labels;
    int active = 0;
    bool (*load)(void*, int, Content&) = nullptr;
    void* context = nullptr;
  };
  // Screen rows the sheet covers; it sits at the top or the bottom edge.
  struct Sheet {
    int top;
    int height;
  };

  explicit DictionaryDefinitionActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, Content content,
                                        Tabs tabs, Background background, void* backgroundContext, Sheet sheet)
      : Activity("DictionaryDefinition", renderer, mappedInput),
        headword(std::move(content.headword)),
        definition(std::move(content.definition)),
        htmlDefinition(content.html),
        tabs(std::move(tabs)),
        background(background),
        backgroundContext(backgroundContext),
        sheet(sheet) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
  // Part of the reading flow (opened from the page mid-read), so it follows
  // the reading surface's night-mode polarity like the word-select overlay.
  bool appliesNightMode() const override { return true; }

 private:
  // One wrapped display line: a byte span of `definition`. Wrapping keeps
  // lines under the screen width, so uint16_t length is ample.
  struct Line {
    uint32_t start;
    uint16_t len;
  };

  struct BodyArea {
    int width;
    int height;
  };

  void turnPage(int delta);
  void layout();
  void showTab(int index);
  bool hasTabs() const { return tabs.labels.size() > 1; }
  int headerHeight() const;
  void drawTabs(int top) const;
  void drawFrame() const;
  void drawPageDots() const;

  BodyArea bodyArea() const;
  bool layoutHtmlPages();
  void wrapText();
  int measureSpan(int fontId, const char* text, size_t len) const;
  void drawBody(int fontId, int x, int startY) const;

  std::string headword;
  // layout() normalizes embedded NULs (StarDict multi-type
  // separators) to newlines so C-string APIs see the whole text.
  std::string definition;
  bool htmlDefinition;
  Tabs tabs;
  const Background background;
  void* const backgroundContext;
  const Sheet sheet;
  // Styled path: reader-identical Pages laid out from the HTML definition.
  // Empty means the plain-text span path below is active.
  std::vector<std::unique_ptr<Page>> pages;
  std::vector<Line> lines;
  int currentPage = 0;
  int totalPages = 1;
  int linesPerPage = 1;
  ButtonNavigator buttonNavigator;
};
