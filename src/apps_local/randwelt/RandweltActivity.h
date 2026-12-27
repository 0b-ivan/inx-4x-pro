#pragma once

// „Randwelt“ auf dem Gerät: Bildschirme, Eingabe und Speichern. Die Regeln
// stehen in RandweltCore, die Zeichnungen in RandweltArt.

#include <cstdint>
#include <memory>

#include "../../activities/Activity.h"
#include "RandweltBook.h"
#include "RandweltCore.h"

namespace randwelt {
class Sketch;
}

class RandweltActivity final : public Activity {
 public:
  RandweltActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Randwelt", renderer, mappedInput) {}
  ~RandweltActivity() override = default;

  static std::unique_ptr<Activity> create(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class Screen : uint8_t { Create, Tavern, Report, Hero, Bag, Item, Cellar, Fight, Log };
  enum class Action : uint8_t {
    PickRace,
    PickClass,
    PointUp,
    PointDown,
    Next,
    Previous,
    PickName,
    TypeName,
    Begin,
    Accept,
    OpenReport,
    ReadOn,
    Tab,
    Train,
    OpenItem,
    Equip,
    Sell,
    CloseItem,
    Fight,
    Skip,
    ShowLog,
    CloseFight,
    Restart,
    Warden,
    ToggleBook
  };
  struct Hit {
    int16_t x, y, w, h;
    Action action;
    int16_t arg;
  };
  // Ein Standbild des Kampfs.
  struct Frame {
    uint8_t round;
    uint8_t enemyTurn;
    uint8_t phase;  // 0 Start, 1 Anlauf, 2 Treffer, 3 Ende
  };

  static constexpr int kMaxHits = 24;
  static constexpr int kMaxFrames = randwelt::kMaxRounds * 4 + 2;

  void handle(Action action, int arg);
  void show(Screen next);
  void persist();
  void back();
  void startFight(bool warden);
  void takeBookGains();
  void persistBook();
  bool wordQuest() const;
  // Titel, Aufgabe und Ergebnis eines Auftrags; word ersetzt sie durch die Wortjagd.
  randwelt::QuestText questTexts(int id, const char* word);
  const char* foeName();
  void askName();

  void addHit(int x, int y, int w, int h, Action action, int arg = 0);
  void button(const randwelt::Sketch& sketch, const char* label, int x, int y, int w, int h, Action action, int arg,
              bool primary, bool enabled = true);
  void head(const randwelt::Sketch& sketch, const char* title, const char* right);
  void tabs(const randwelt::Sketch& sketch);
  void text(int font, int x, int centerY, const char* value, int align = 0, bool bold = false, bool black = true);
  int wrapped(int font, int x, int top, int width, const char* value, int maxLines = 4);

  void drawCreate(const randwelt::Sketch& sketch);
  void drawTavern(const randwelt::Sketch& sketch);
  void drawReport(const randwelt::Sketch& sketch);
  void drawHero(const randwelt::Sketch& sketch);
  void drawBag(const randwelt::Sketch& sketch);
  void drawItem(const randwelt::Sketch& sketch);
  void drawCellar(const randwelt::Sketch& sketch);
  void drawFight(const randwelt::Sketch& sketch);
  void drawLog(const randwelt::Sketch& sketch);

  Screen screen = Screen::Create;
  randwelt::State state{};
  randwelt::Report report{};
  randwelt::Fight fightResult{};
  randwelt::BookState book{};
  char sealMessage[randwelt::kTitleBytes + 32] = {};
  char questLines[3][randwelt::kWordBytes + 64] = {};
  char foeLine[32] = {};
  char reportWord[randwelt::kWordBytes] = {};

  // Entwurf während der Heldenerstellung.
  int step = 0;
  int draftRace = -1;
  int draftClass = -1;
  uint8_t draftPoints[randwelt::kAttrCount] = {};
  char draftName[randwelt::kNameBytes] = {};

  int picked = 0;
  bool confirmRestart = false;
  bool saveFailed = false;

  Frame frames[kMaxFrames] = {};
  int frameCount = 0;
  int frame = 0;
  int drawnFrame = -1;
  uint32_t frameDrawnAt = 0;

  Hit hits[kMaxHits] = {};
  int hitCount = 0;
};
