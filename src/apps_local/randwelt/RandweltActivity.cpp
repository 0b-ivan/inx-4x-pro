#include "RandweltActivity.h"

#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstring>

#include "../../CrossPointState.h"
#include "../../activities/util/KeyboardEntryActivity.h"
#include "../../fontIds.h"
#include "../Shelf.h"
#include "RandweltArt.h"
#include "RandweltPages.h"
#include "RandweltSave.h"

namespace rw = randwelt;

namespace {
// Zusätzliche Pause nach jedem gezeichneten Kampfbild.
constexpr uint32_t kFrameMs = 150;
constexpr uint32_t kFirstFrameMs = 700;

constexpr int kAlignLeft = 0;
constexpr int kAlignCenter = 1;
constexpr int kAlignRight = 2;

constexpr const char* kNames[12] = {"Alva",  "Bodo",  "Cleo", "Darian", "Elif", "Fenn",
                                    "Gunda", "Hauke", "Ilvy", "Jaro",   "Kuno", "Liv"};

const char* coins(const uint32_t n) { return n == 1 ? "Münze" : "Münzen"; }
const char* pages(const uint32_t n) { return n == 1 ? "Seite" : "Seiten"; }

// „+2 Wissen  -1 Kraft“, leer ohne Bonus.
void modText(const int8_t mod[rw::kAttrCount], char* out, const size_t size) {
  out[0] = '\0';
  size_t used = 0;
  for (int k = 0; k < rw::kAttrCount && used < size; ++k) {
    if (mod[k] == 0) continue;
    const int n = snprintf(out + used, size - used, "%s%+d %s", used ? "  " : "", mod[k], rw::attrName(k));
    if (n < 0) return;
    used += static_cast<size_t>(n);
  }
}
}  // namespace

std::unique_ptr<Activity> RandweltActivity::create(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  return makeUniqueNoThrow<RandweltActivity>(renderer, mappedInput);
}

void RandweltActivity::onEnter() {
  Activity::onEnter();
  confirmRestart = false;
  saveFailed = false;
  sealMessage[0] = '\0';
  if (!rw::loadBook(book)) book = rw::BookState{};
  if (rw::load(state)) {
    const uint32_t pages = rw::takeStoredPages();
    if (pages > 0) {
      rw::readPages(state, pages);
      persist();
    }
    takeBookGains();
    screen = Screen::Tavern;
    if (!state.hasQuest && !state.hasReport) rw::rollOffers(state);
  } else {
    screen = Screen::Create;
    step = 0;
    draftRace = draftClass = -1;
    draftName[0] = '\0';
    memset(draftPoints, 0, sizeof(draftPoints));
  }
  requestUpdate();
}

void RandweltActivity::persist() {
  saveFailed = !rw::save(state);
  if (saveFailed) LOG_ERR("RAND", "Could not save the hero");
}

void RandweltActivity::persistBook() {
  if (!rw::saveBook(book)) LOG_ERR("RAND", "Could not store the book state");
}

// Münzen und Siegel, die beim Lesen angefallen sind.
void RandweltActivity::takeBookGains() {
  bool changed = false;
  if (book.looseCoins) {
    state.gold += book.looseCoins;
    book.looseCoins = 0;
    changed = true;
  }
  if (book.sealPending) {
    if (rw::giveSeal(state)) {
      book.sealPending = 0;
      snprintf(sealMessage, sizeof(sealMessage), "Siegel erhalten für: %s", book.sealTitle);
      changed = true;
    } else {
      snprintf(sealMessage, sizeof(sealMessage), "Tasche voll, dein Buchsiegel wartet.");
    }
  }
  if (changed) {
    persist();
    persistBook();
  }
}

bool RandweltActivity::wordQuest() const { return book.questWord[0] != '\0'; }

rw::QuestText RandweltActivity::questTexts(const int id, const char* word) {
  if (!word || !word[0]) return rw::questText(id);
  snprintf(questLines[0], sizeof(questLines[0]), "Entlaufenes Wort: „%s“", word);
  snprintf(questLines[1], sizeof(questLines[1]), "Du hast es nachgeschlagen. Jetzt ist es aus dem Satz geflohen.");
  snprintf(questLines[2], sizeof(questLines[2]), "Du fängst „%s“ ein. Diesmal merkst du es dir.", word);
  return rw::QuestText{questLines[0], questLines[1], questLines[2]};
}

const char* RandweltActivity::foeName() {
  if (!fightResult.chapter) return rw::enemy(fightResult.enemy).name;
  snprintf(foeLine, sizeof(foeLine), "Hüter von Kapitel %d", fightResult.chapter);
  return foeLine;
}

void RandweltActivity::show(const Screen next) {
  screen = next;
  // Ein wartendes Siegel passt vielleicht inzwischen in die Tasche.
  if (next == Screen::Tavern && book.sealPending) takeBookGains();
  if (next != Screen::Hero) confirmRestart = false;
  if (next == Screen::Tavern && !state.hasQuest && !state.hasReport && !state.hasOffers) {
    rw::rollOffers(state);
    persist();
  }
  requestUpdate();
}

void RandweltActivity::back() {
  switch (screen) {
    case Screen::Create:
      if (step > 0) {
        --step;
        requestUpdate();
        return;
      }
      break;
    case Screen::Report:
      show(Screen::Tavern);
      return;
    case Screen::Item:
      show(Screen::Bag);
      return;
    case Screen::Fight:
    case Screen::Log:
      show(fightResult.chapter ? Screen::Tavern : Screen::Cellar);
      return;
    case Screen::Hero:
    case Screen::Bag:
    case Screen::Cellar:
      show(Screen::Tavern);
      return;
    case Screen::Tavern:
      break;
  }
  shelf::leave(renderer, mappedInput);
}

void RandweltActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    back();
    return;
  }

  // Das nächste Kampfbild erst, wenn das letzte auf dem Schirm steht.
  if (screen == Screen::Fight && drawnFrame == frame && frame + 1 < frameCount &&
      millis() - frameDrawnAt >= (frame == 0 ? kFirstFrameMs : kFrameMs)) {
    ++frame;
    requestUpdate();
  }

  int x = 0;
  int y = 0;
  if (!mappedInput.wasScreenTapped(x, y)) return;
  Hit found{};
  bool any = false;
  {
    RenderLock lock;
    for (int i = hitCount - 1; i >= 0 && !any; --i) {
      const Hit& h = hits[i];
      if (x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h) {
        found = h;
        any = true;
      }
    }
    if (any) hitCount = 0;  // ein zweiter Tipp trifft nichts Veraltetes
  }
  if (any) handle(found.action, found.arg);
}

void RandweltActivity::startFight(const bool warden) {
  if (warden ? (state.rest != 0 || !book.wardenChapter) : !rw::canFight(state)) {
    requestUpdate();
    return;
  }
  RenderLock lock;
  fightResult = warden ? rw::fightWarden(state, book.wardenChapter) : rw::fight(state);
  persist();
  if (warden && fightResult.won) {
    book.wardenChapter = 0;
    persistBook();
  }
  frameCount = 0;
  frames[frameCount++] = Frame{0, 0, 0};
  for (uint8_t i = 0; i < fightResult.rounds; ++i) {
    const rw::Round& r = fightResult.round[i];
    frames[frameCount++] = Frame{i, 0, 1};
    frames[frameCount++] = Frame{i, 0, 2};
    if (r.enemyHp > 0) {
      if (!r.unseen) frames[frameCount++] = Frame{i, 1, 1};
      frames[frameCount++] = Frame{i, 1, 2};
    }
  }
  frames[frameCount++] = Frame{static_cast<uint8_t>(fightResult.rounds - 1), 0, 3};
  frame = 0;
  drawnFrame = -1;
  screen = Screen::Fight;
  requestUpdate();
}

void RandweltActivity::askName() {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, "Name des Helden",
                                                           std::string(draftName), rw::kNameBytes - 1);
  if (!keyboard) {
    LOG_ERR("RAND", "OOM: keyboard");
    requestUpdate();
    return;
  }
  startActivityForResult(std::move(keyboard), [this](const ActivityResult& result) {
    if (result.isCancelled || !std::holds_alternative<KeyboardResult>(result.data)) return;
    snprintf(draftName, sizeof(draftName), "%s", std::get<KeyboardResult>(result.data).text.c_str());
  });
}

void RandweltActivity::handle(const Action action, const int arg) {
  if (action != Action::Restart) confirmRestart = false;
  switch (action) {
    case Action::PickRace:
      draftRace = arg;
      memset(draftPoints, 0, sizeof(draftPoints));
      break;
    case Action::PickClass:
      draftClass = arg;
      break;
    case Action::PointUp:
      ++draftPoints[arg];
      break;
    case Action::PointDown:
      if (draftPoints[arg] > 0) --draftPoints[arg];
      break;
    case Action::Next:
      ++step;
      break;
    case Action::Previous:
      --step;
      break;
    case Action::PickName:
      snprintf(draftName, sizeof(draftName), "%s", kNames[arg]);
      break;
    case Action::TypeName:
      askName();
      return;
    case Action::Begin:
      rw::createHero(state, static_cast<uint32_t>(millis()) * 2654435761u, draftRace, draftClass, draftName,
                     draftPoints);
      rw::takeStoredPages();  // Seiten eines früheren Helden verfallen
      book = rw::BookState{};
      rw::rollOffers(state);
      persist();
      show(Screen::Tavern);
      return;
    case Action::Accept:
      // Ein nachgeschlagenes Wort ersetzt den ersten Aushang.
      if (arg == 0 && book.wordCount && !state.hasQuest && !state.hasReport) {
        rw::startWordQuest(book);
        persistBook();
      } else {
        book.questWord[0] = '\0';
      }
      rw::accept(state, arg);
      persist();
      break;
    case Action::OpenReport:
      report = rw::collect(state);
      sealMessage[0] = '\0';
      if (wordQuest()) {
        // Entlaufene Wörter bringen die Münzen doppelt.
        state.gold += report.gold;
        report.gold = static_cast<uint16_t>(report.gold * 2);
        snprintf(reportWord, sizeof(reportWord), "%s", book.questWord);
        book.questWord[0] = '\0';
        persistBook();
      } else {
        reportWord[0] = '\0';
      }
      persist();
      takeBookGains();
      show(Screen::Report);
      return;
    case Action::ReadOn:
      onSelectBook(APP_STATE.openEpubPath);
      return;
    case Action::Tab:
      show(static_cast<Screen>(arg));
      return;
    case Action::Train:
      if (rw::train(state, arg)) persist();
      break;
    case Action::OpenItem:
      picked = arg;
      show(Screen::Item);
      return;
    case Action::Equip:
      rw::equip(state, picked);
      persist();
      show(Screen::Bag);
      return;
    case Action::Sell:
      rw::sell(state, picked);
      persist();
      show(Screen::Bag);
      return;
    case Action::CloseItem:
      show(Screen::Bag);
      return;
    case Action::Fight:
      startFight(false);
      return;
    case Action::Warden:
      startFight(true);
      return;
    case Action::ToggleBook:
      book.hidden = !book.hidden;
      book.coinDue = 0;
      persistBook();
      break;
    case Action::Skip:
      frame = frameCount - 1;
      break;
    case Action::ShowLog:
      show(Screen::Log);
      return;
    case Action::CloseFight:
      show(fightResult.chapter ? Screen::Tavern : Screen::Cellar);
      return;
    case Action::Restart:
      if (!confirmRestart) {
        confirmRestart = true;
        break;
      }
      if (rw::erase()) onEnter();
      return;
  }
  requestUpdate();
}

void RandweltActivity::addHit(const int x, const int y, const int w, const int h, const Action action, const int arg) {
  if (hitCount >= kMaxHits) {
    LOG_ERR("RAND", "Too many tap targets");
    return;
  }
  hits[hitCount++] =
      Hit{static_cast<int16_t>(x),  static_cast<int16_t>(y), static_cast<int16_t>(w), static_cast<int16_t>(h), action,
          static_cast<int16_t>(arg)};
}

void RandweltActivity::text(const int font, int x, const int centerY, const char* value, const int align,
                            const bool bold, const bool black) {
  const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  if (align != kAlignLeft) {
    const int width = renderer.getTextWidth(font, value, style);
    x -= align == kAlignCenter ? width / 2 : width;
  }
  renderer.drawText(font, x, centerY - renderer.getLineHeight(font) / 2, value, black, style);
}

int RandweltActivity::wrapped(const int font, const int x, int top, const int width, const char* value,
                              const int maxLines) {
  const int lineHeight = renderer.getLineHeight(font);
  for (const auto& line : renderer.wrappedText(font, value, width, maxLines)) {
    renderer.drawText(font, x, top, line.c_str(), true);
    top += lineHeight;
  }
  return top;
}

void RandweltActivity::button(const rw::Sketch& sketch, const char* label, const int x, const int y, const int w,
                              const int h, const Action action, const int arg, const bool primary, const bool enabled) {
  const bool filled = primary && enabled;
  if (filled) {
    sketch.card(x, y, w, h);
    sketch.inked(x + 6, y + 6, w - 12, h - 12);
  } else {
    sketch.box(x, y, w, h, enabled ? 2 : 1);
  }
  // Ein gesperrter Knopf hat nur einen dünnen Rahmen und keine Fettschrift.
  text(UI_12_FONT_ID, x + w / 2, y + h / 2, label, kAlignCenter, enabled, !filled);
  if (enabled) addHit(x, y, w, h, action, arg);
}

void RandweltActivity::head(const rw::Sketch& sketch, const char* title, const char* right) {
  const auto shown = renderer.truncatedText(SKETCH_TITLE_FONT_ID, title, 436);
  text(SKETCH_TITLE_FONT_ID, 22, 58, shown.c_str());
  const int width = renderer.getTextWidth(SKETCH_TITLE_FONT_ID, shown.c_str());
  sketch.line(16, 86, 40 + (width > 400 ? 400 : width), 83, 3, 9);
  if (right) text(SMALL_FONT_ID, 458, 24, right, kAlignRight);
}

void RandweltActivity::tabs(const rw::Sketch& sketch) {
  constexpr const char* labels[4] = {"Taverne", "Held", "Tasche", "Keller"};
  constexpr Screen screens[4] = {Screen::Tavern, Screen::Hero, Screen::Bag, Screen::Cellar};
  renderer.drawLine(0, 744, renderer.getScreenWidth() - 1, 744, 2, true);
  for (int i = 0; i < 4; ++i) {
    const int x = i * 120;
    const bool selected = screen == screens[i] || (i == 0 && screen == Screen::Report);
    if (selected) sketch.inked(x + 8, 752, 104, 40);
    text(UI_10_FONT_ID, x + 60, 772, labels[i], kAlignCenter, selected, !selected);
    addHit(x, 744, 120, 56, Action::Tab, static_cast<int>(screens[i]));
  }
}

void RandweltActivity::drawCreate(const rw::Sketch& sketch) {
  constexpr const char* titles[4] = {"Wer bist du?", "Dein Beruf", "Deine Stärken", "Dein Name"};
  char line[64];
  snprintf(line, sizeof(line), "Schritt %d von 4", step + 1);
  head(sketch, titles[step], line);

  bool ready = false;
  if (step == 0) {
    for (int i = 0; i < rw::kRaceCount; ++i) {
      const int y = 108 + i * 147;
      const rw::RaceInfo& race = rw::raceInfo(i);
      sketch.card(24, y, 420, 134);
      if (draftRace == i) sketch.box(31, y + 6, 406, 123, 4, false);
      text(SKETCH_TITLE_FONT_ID, 46, y + 26, race.name);
      text(SMALL_FONT_ID, 46, y + 74, race.about);
      char mods[64];
      modText(race.mod, mods, sizeof(mods));
      text(UI_10_FONT_ID, 46, y + 98, mods[0] ? mods : "+2 freie Punkte", kAlignLeft, true);
      text(SMALL_FONT_ID, 46, y + 117, race.perk);
      addHit(24, y, 420, 134, Action::PickRace, i);
    }
    ready = draftRace >= 0;
  } else if (step == 1) {
    for (int i = 0; i < rw::kClassCount; ++i) {
      const int y = 108 + i * 192;
      const rw::ClassInfo& info = rw::classInfo(i);
      sketch.card(24, y, 420, 178);
      if (draftClass == i) sketch.box(31, y + 6, 406, 166, 4, false);
      sketch.hero(368, y + 168, draftRace, i, false, 5);
      text(SKETCH_TITLE_FONT_ID, 46, y + 30, info.name);
      wrapped(SMALL_FONT_ID, 46, y + 68, 280, info.about, 2);
      snprintf(line, sizeof(line), "Schaden aus %s", rw::attrName(info.main));
      text(UI_10_FONT_ID, 46, y + 114, line, kAlignLeft, true);
      wrapped(SMALL_FONT_ID, 46, y + 128, 250, info.perk, 2);
      addHit(24, y, 420, 178, Action::PickClass, i);
    }
    ready = draftClass >= 0;
  } else if (step == 2) {
    const int total = rw::freePoints(draftRace);
    int left = total;
    for (const uint8_t p : draftPoints) left -= p;
    snprintf(line, sizeof(line), "Noch %d von %d Punkten", left, total);
    text(UI_12_FONT_ID, 240, 128, line, kAlignCenter, true);
    sketch.card(24, 160, 420, 320);
    const rw::Attr main = rw::classInfo(draftClass).main;
    constexpr const char* notes[rw::kAttrCount] = {"mehr Rüstung", "Kritisch, Ausweichen", "mehr Münzen", "mehr Leben"};
    for (int k = 0; k < rw::kAttrCount; ++k) {
      const int y = 160 + k * 80;
      if (k) sketch.line(40, y, 430, y, 1);
      text(UI_12_FONT_ID, 42, y + 26, rw::attrName(k), kAlignLeft, true);
      text(SMALL_FONT_ID, 42, y + 56, k == main ? "macht deinen Schaden" : notes[k]);
      button(sketch, "-", 254, y + 18, 46, 44, Action::PointDown, k, false, draftPoints[k] > 0);
      snprintf(line, sizeof(line), "%d", 5 + rw::raceInfo(draftRace).mod[k] + draftPoints[k]);
      text(UI_12_FONT_ID, 336, y + 40, line, kAlignCenter, true);
      button(sketch, "+", 372, y + 18, 46, 44, Action::PointUp, k, false, left > 0);
    }
    snprintf(line, sizeof(line), "Tipp: %s und etwas Zähigkeit.", rw::attrName(main));
    text(SMALL_FONT_ID, 240, 530, line, kAlignCenter);
    ready = left == 0;
  } else {
    sketch.card(150, 104, 180, 200);
    sketch.hero(240, 294, draftRace, draftClass);
    snprintf(line, sizeof(line), "%s · %s", rw::raceInfo(draftRace).name, rw::classInfo(draftClass).name);
    text(UI_10_FONT_ID, 240, 330, line, kAlignCenter);
    for (int i = 0; i < 12; ++i) {
      const int x = 24 + (i % 3) * 146;
      const int y = 354 + (i / 3) * 58;
      const bool selected = strcmp(draftName, kNames[i]) == 0;
      if (selected) {
        sketch.inked(x, y, 128, 46);
      } else {
        sketch.box(x, y, 128, 46, 1);
      }
      text(UI_10_FONT_ID, x + 64, y + 23, kNames[i], kAlignCenter, selected, !selected);
      addHit(x, y, 128, 46, Action::PickName, i);
    }
    button(sketch, draftName[0] ? draftName : "Eigener Name ...", 90, 592, 300, 48, Action::TypeName, 0, false);
    ready = draftName[0] != '\0';
  }

  if (step > 0) button(sketch, "Zurück", 30, 700, 190, 56, Action::Previous, 0, false);
  const int x = step > 0 ? 244 : 90;
  const int w = step > 0 ? 200 : 300;
  if (step < 3) {
    button(sketch, "Weiter", x, 700, w, 56, Action::Next, 0, true, ready);
  } else {
    button(sketch, "Los geht's", x, 700, w, 56, Action::Begin, 0, true, ready);
  }
}

void RandweltActivity::drawTavern(const rw::Sketch& sketch) {
  char line[96];
  snprintf(line, sizeof(line), "Stufe %d · %u %s", state.level, static_cast<unsigned>(state.gold), coins(state.gold));
  head(sketch, "Zum Eselsohr", line);

  if (state.hasReport) {
    sketch.card(24, 130, 420, 220);
    text(SKETCH_TITLE_FONT_ID, 240, 180, "Dein Held ist da!", kAlignCenter);
    const auto title = renderer.truncatedText(UI_10_FONT_ID, questTexts(state.report.id, book.questWord).title, 390);
    text(UI_10_FONT_ID, 240, 232, title.c_str(), kAlignCenter);
    button(sketch, "Bericht lesen", 120, 268, 240, 56, Action::OpenReport, 0, true);
  } else if (state.hasQuest) {
    const rw::QuestText quest = questTexts(state.quest.id, book.questWord);
    sketch.card(24, 118, 420, 300);
    text(SMALL_FONT_ID, 44, 144, "Unterwegs");
    wrapped(UI_12_FONT_ID, 44, 166, 380, quest.title, 2);
    wrapped(UI_10_FONT_ID, 44, 242, 380, quest.task, 3);
    sketch.bar(44, 352, 380, state.quest.have, state.quest.need);
    snprintf(line, sizeof(line), "%d von %d Seiten", state.quest.have, state.quest.need);
    text(SMALL_FONT_ID, 424, 392, line, kAlignRight);
    wrapped(UI_10_FONT_ID, 44, 448, 392, "Jede gelesene Seite bringt deinen Helden einen Schritt weiter.", 3);
    if (!APP_STATE.openEpubPath.empty()) button(sketch, "Weiterlesen", 90, 580, 300, 60, Action::ReadOn, 0, true);
  } else {
    snprintf(line, sizeof(line), "Tintenvorrat: %d von %d Seiten", state.ink, rw::kInkMax);
    text(SMALL_FONT_ID, 24, 112, line);
    sketch.bar(300, 104, 144, state.ink, rw::kInkMax);
    constexpr const char* loot[rw::kOfferCount] = {"Münzen, selten Beute", "Münzen, oft Beute", "sichere Beute"};
    // Unten braucht der Hüterknopf oder die Siegelmeldung Platz.
    const int step = book.wardenChapter ? 178 : sealMessage[0] ? 192 : 198;
    for (int i = 0; i < rw::kOfferCount; ++i) {
      const int y = 134 + i * step;
      const char* word = i == 0 && book.wordCount ? book.words[0] : nullptr;
      const rw::QuestText quest = questTexts(state.offer[i], word);
      sketch.card(24, y, 420, step - 18);
      const int after = wrapped(UI_10_FONT_ID, 42, y + 14, 390, quest.title, 2);
      wrapped(SMALL_FONT_ID, 42, after + 4, 390, quest.task, 3);
      snprintf(line, sizeof(line), "%d Seiten", rw::questNeed(i));
      text(UI_10_FONT_ID, 42, y + step - 42, line, kAlignLeft, true);
      text(SMALL_FONT_ID, 428, y + step - 42, word ? "doppelte Münzen" : loot[i], kAlignRight);
      addHit(24, y, 420, step - 18, Action::Accept, i);
    }
  }
  if (book.wardenChapter) {
    char label[64];
    if (state.rest) {
      snprintf(label, sizeof(label), "Hüter wartet · erst %d %s ruhen", state.rest, pages(state.rest));
    } else {
      snprintf(label, sizeof(label), "Hüter von Kapitel %d bekämpfen", book.wardenChapter);
    }
    button(sketch, label, 16, 668, 440, 52, Action::Warden, 0, true, state.rest == 0);
  } else if (sealMessage[0]) {
    const auto shown = renderer.truncatedText(SMALL_FONT_ID, sealMessage, 448, EpdFontFamily::BOLD);
    text(SMALL_FONT_ID, 240, 722, shown.c_str(), kAlignCenter, true);
  }
  if (saveFailed) text(SMALL_FONT_ID, 240, 728, "Speichern fehlgeschlagen. SD-Karte prüfen.", kAlignCenter, true);
  tabs(sketch);
}

void RandweltActivity::drawReport(const rw::Sketch& sketch) {
  const rw::QuestText quest = questTexts(report.id, reportWord);
  head(sketch, "Heimkehr", nullptr);
  sketch.card(24, 118, 420, 270);
  const int after = wrapped(UI_12_FONT_ID, 44, 136, 380, quest.title, 2);
  wrapped(UI_10_FONT_ID, 44, after + 14, 380, quest.result, 5);
  char line[64];
  snprintf(line, sizeof(line), "+ %d %s", report.gold, coins(report.gold));
  text(UI_12_FONT_ID, 44, 424, line, kAlignLeft, true);
  snprintf(line, sizeof(line), "+ %d Erfahrung", report.xp);
  text(UI_12_FONT_ID, 44, 464, line, kAlignLeft, true);
  int y = 500;
  if (report.hasItem) {
    sketch.card(24, y, 420, 80);
    text(UI_12_FONT_ID, 44, y + 26, rw::itemName(report.item.name), kAlignLeft, true);
    if (report.sold) {
      snprintf(line, sizeof(line), "Tasche voll, verkauft (+%d)", report.sold);
    } else {
      snprintf(line, sizeof(line), "+%d, liegt in der Tasche", report.item.value);
      addHit(24, y, 420, 80, Action::Tab, static_cast<int>(Screen::Bag));
    }
    text(SMALL_FONT_ID, 44, y + 58, line);
    y += 100;
  }
  if (report.levelUp) {
    snprintf(line, sizeof(line), "Stufe %d erreicht!", state.level);
    text(SKETCH_TITLE_FONT_ID, 240, y + 22, line, kAlignCenter);
  }
  button(sketch, "Zur Taverne", 120, 660, 240, 56, Action::Tab, static_cast<int>(Screen::Tavern), true);
  tabs(sketch);
}

void RandweltActivity::drawHero(const rw::Sketch& sketch) {
  char line[96];
  snprintf(line, sizeof(line), "%u %s", static_cast<unsigned>(state.gold), coins(state.gold));
  head(sketch, state.name, line);
  snprintf(line, sizeof(line), "%s · %s · Stufe %d", rw::raceInfo(state.race).name, rw::classInfo(state.cls).name,
           state.level);
  text(SMALL_FONT_ID, 24, 110, line);
  sketch.bar(24, 128, 320, state.xp, rw::xpNeeded(state));
  snprintf(line, sizeof(line), "%d/%d", state.xp, rw::xpNeeded(state));
  text(SMALL_FONT_ID, 446, 136, line, kAlignRight);
  snprintf(line, sizeof(line), "Angriff %d · Rüstung %d · Leben %d", rw::attack(state), rw::armor(state),
           rw::maxHp(state));
  text(UI_10_FONT_ID, 240, 166, line, kAlignCenter);

  sketch.card(24, 188, 420, 264);
  constexpr const char* notes[rw::kAttrCount] = {"mehr Rüstung", "Kritisch, Ausweichen", "mehr Münzen", "mehr Leben"};
  const rw::Attr main = rw::classInfo(state.cls).main;
  for (int k = 0; k < rw::kAttrCount; ++k) {
    const int y = 188 + k * 66;
    if (k) sketch.line(40, y, 430, y, 1);
    text(UI_10_FONT_ID, 42, y + 22, rw::attrName(k), kAlignLeft, true);
    if (k == main) {
      snprintf(line, sizeof(line), "Schaden, %s", notes[k]);
    } else {
      snprintf(line, sizeof(line), "%s", notes[k]);
    }
    text(SMALL_FONT_ID, 42, y + 47, line);
    snprintf(line, sizeof(line), "%d", rw::effective(state, k));
    text(UI_12_FONT_ID, 264, y + 33, line, kAlignCenter, true);
    const uint32_t cost = rw::trainCost(state, k);
    snprintf(line, sizeof(line), "+1 · %u", static_cast<unsigned>(cost));
    button(sketch, line, 302, y + 11, 126, 44, Action::Train, k, false, state.gold >= cost);
  }

  sketch.card(24, 472, 420, 174);
  for (int i = 0; i < rw::kSlotCount; ++i) {
    const rw::Item& item = state.equipped[i];
    const int y = 472 + i * 58;
    if (i) sketch.line(40, y, 430, y, 1);
    text(SMALL_FONT_ID, 42, y + 17, rw::slotName(i));
    text(UI_10_FONT_ID, 42, y + 42, rw::itemName(item.name), kAlignLeft, true);
    snprintf(line, sizeof(line), "+%d", item.value);
    text(UI_12_FONT_ID, 426, y + 42, line, kAlignRight, true);
    char mods[96];
    modText(item.mod, mods, sizeof(mods));
    if (mods[0]) text(SMALL_FONT_ID, 426, y + 17, mods, kAlignRight);
  }
  snprintf(line, sizeof(line), "Spiel im Buch: %s", book.hidden ? "aus" : "an");
  button(sketch, line, 24, 656, 420, 40, Action::ToggleBook, 0, false);
  button(sketch, confirmRestart ? "Held wirklich löschen?" : "Neuen Helden anlegen", 60, 700, 360, 40, Action::Restart,
         0, false);
  tabs(sketch);
}

void RandweltActivity::drawBag(const rw::Sketch& sketch) {
  char line[128];
  snprintf(line, sizeof(line), "%u %s", static_cast<unsigned>(state.gold), coins(state.gold));
  head(sketch, "Tasche", line);
  snprintf(line, sizeof(line), "%d von %d Plätzen", state.bagCount, rw::kBagSize);
  text(SMALL_FONT_ID, 24, 112, line);
  if (state.bagCount == 0) wrapped(UI_10_FONT_ID, 44, 180, 390, "Noch nichts drin. Beute aus Aufträgen landet hier.");
  for (int i = 0; i < state.bagCount; ++i) {
    const rw::Item& item = state.bag[i];
    const int y = 132 + i * 60;
    sketch.box(24, y, 420, 54, 1);
    text(UI_10_FONT_ID, 40, y + 17, rw::itemName(item.name), kAlignLeft, true);
    char mods[96];
    modText(item.mod, mods, sizeof(mods));
    snprintf(line, sizeof(line), "%s%s%s", rw::slotName(item.slot), mods[0] ? " · " : "", mods);
    text(SMALL_FONT_ID, 40, y + 40, line);
    snprintf(line, sizeof(line), "+%d", item.value);
    text(UI_12_FONT_ID, 396, y + 27, line, kAlignRight, true);
    const int difference = item.value - state.equipped[item.slot].value;
    if (difference != 0) sketch.triangle(420, y + 27, difference > 0);
    addHit(24, y, 420, 56, Action::OpenItem, i);
  }
  tabs(sketch);
}

void RandweltActivity::drawItem(const rw::Sketch& sketch) {
  if (picked >= state.bagCount) return;
  const rw::Item& item = state.bag[picked];
  head(sketch, rw::slotName(item.slot), nullptr);

  const auto card = [&](const char* caption, const rw::Item& shown, const int y) {
    sketch.card(24, y, 420, 112);
    text(SMALL_FONT_ID, 42, y + 22, caption);
    text(UI_12_FONT_ID, 42, y + 56, rw::itemName(shown.name), kAlignLeft, true);
    char mods[96];
    modText(shown.mod, mods, sizeof(mods));
    text(SMALL_FONT_ID, 42, y + 90, mods[0] ? mods : "ohne Bonus");
    char value[8];
    snprintf(value, sizeof(value), "+%d", shown.value);
    text(SKETCH_TITLE_FONT_ID, 426, y + 56, value, kAlignRight);
  };
  card("Aus der Tasche", item, 116);
  card("Trägst du jetzt", state.equipped[item.slot], 252);

  // Probeweise anlegen, um den Unterschied zu zeigen.
  auto after = makeUniqueNoThrow<rw::State>(state);
  if (after) {
    rw::equip(*after, picked);
    text(UI_12_FONT_ID, 26, 408, "Wenn du wechselst", kAlignLeft, true);
    const char* names[5] = {"Angriff", "Rüstung", "Leben", rw::attrName(rw::kGeschick), rw::attrName(rw::kWissen)};
    const int now[5] = {rw::attack(state), rw::armor(state), rw::maxHp(state), rw::effective(state, rw::kGeschick),
                        rw::effective(state, rw::kWissen)};
    const int then[5] = {rw::attack(*after), rw::armor(*after), rw::maxHp(*after), rw::effective(*after, rw::kGeschick),
                         rw::effective(*after, rw::kWissen)};
    for (int i = 0; i < 5; ++i) {
      const int y = 448 + i * 34;
      char line[32];
      text(UI_10_FONT_ID, 42, y, names[i]);
      snprintf(line, sizeof(line), "%d  >  %d", now[i], then[i]);
      text(UI_10_FONT_ID, 330, y, line, kAlignRight, now[i] != then[i]);
      if (now[i] != then[i]) sketch.triangle(368, y, then[i] > now[i]);
    }
  }
  button(sketch, "Anlegen", 24, 640, 420, 56, Action::Equip, 0, true);
  char line[32];
  snprintf(line, sizeof(line), "Verkaufen · %u", static_cast<unsigned>(rw::price(item)));
  button(sketch, line, 24, 712, 250, 50, Action::Sell, 0, false);
  button(sketch, "Zurück", 288, 712, 156, 50, Action::CloseItem, 0, false);
}

void RandweltActivity::drawCellar(const rw::Sketch& sketch) {
  const bool all = state.floor >= rw::kEnemyCount;
  const int dungeon = all ? rw::kDungeonCount - 1 : state.floor / rw::kEnemiesPerDungeon;
  const int first = dungeon * rw::kEnemiesPerDungeon;
  const rw::DungeonInfo& place = rw::dungeonInfo(dungeon);
  char line[96];
  snprintf(line, sizeof(line), "%d von %d besiegt", state.floor - first, rw::kEnemiesPerDungeon);
  head(sketch, place.name, line);
  text(SMALL_FONT_ID, 26, 112, place.about);
  if (all) {
    sketch.card(24, 160, 420, 200);
    wrapped(UI_12_FONT_ID, 46, 190, 376, place.cleared, 5);
    tabs(sketch);
    return;
  }
  for (int row = 0; row < rw::kEnemiesPerDungeon; ++row) {
    const int i = first + row;
    const int y = 132 + row * 45;
    const bool current = i == state.floor;
    if (current) {
      sketch.inked(24, y, 420, 40);
    } else {
      sketch.box(24, y, 420, 40, 1);
    }
    snprintf(line, sizeof(line), "%d. %s", row + 1, i <= state.floor ? rw::enemy(i).name : "???");
    text(UI_10_FONT_ID, 40, y + 20, line, kAlignLeft, current, !current);
    if (i < state.floor) {
      sketch.line(406, y + 20, 414, y + 29, 3);
      sketch.line(414, y + 29, 430, y + 8, 3);
    }
  }
  const rw::Enemy& foe = rw::enemy(state.floor);
  snprintf(line, sizeof(line), "Leben %d · Schaden %d · Rüstung %d", foe.hp, foe.damage, foe.armor);
  if (dungeon == 0) {
    text(SMALL_FONT_ID, 240, 608, line, kAlignCenter);
  } else {
    text(SMALL_FONT_ID, 240, 597, line, kAlignCenter);
    text(UI_10_FONT_ID, 240, 622, rw::traitText(foe.trait), kAlignCenter, true);
  }
  if (state.rest > 0) {
    snprintf(line, sizeof(line), "Erholung: noch %d %s", state.rest, pages(state.rest));
  } else {
    snprintf(line, sizeof(line), "Kämpfen");
  }
  button(sketch, line, 60, 646, 360, 60, Action::Fight, 0, true, rw::canFight(state));
  tabs(sketch);
}

void RandweltActivity::drawFight(const rw::Sketch& sketch) {
  const Frame& f = frames[frame];
  const rw::Round& r = fightResult.round[f.round];
  int heroHp = f.round > 0 ? fightResult.round[f.round - 1].heroHp : fightResult.heroMax;
  int enemyHp = f.round > 0 ? fightResult.round[f.round - 1].enemyHp : fightResult.enemyMax;
  // Geheilt wird erst nach dem Schlag des Gegners.
  if (f.phase > 0) {
    if (f.enemyTurn) {
      enemyHp = f.phase >= 2 ? r.enemyHp : r.enemyHp - r.healed;
      if (f.phase >= 2) heroHp = r.heroHp;
    } else if (f.phase >= 2) {
      enemyHp = r.enemyHp - r.healed;
    }
    if (f.phase == 3) {
      enemyHp = r.enemyHp;
      heroHp = r.heroHp;
    }
  }

  char line[64];
  snprintf(line, sizeof(line), "Runde %d", f.round + 1);
  head(sketch, "Kampf", line);
  const auto hero = renderer.truncatedText(UI_10_FONT_ID, state.name, 190, EpdFontFamily::BOLD);
  text(UI_10_FONT_ID, 24, 116, hero.c_str(), kAlignLeft, true);
  sketch.bar(24, 134, 190, heroHp, fightResult.heroMax);
  snprintf(line, sizeof(line), "%d/%d", heroHp, fightResult.heroMax);
  text(SMALL_FONT_ID, 214, 170, line, kAlignRight);
  text(UI_10_FONT_ID, 456, 116, foeName(), kAlignRight, true);
  sketch.bar(266, 134, 190, enemyHp, fightResult.enemyMax);
  snprintf(line, sizeof(line), "%d/%d", enemyHp, fightResult.enemyMax);
  text(SMALL_FONT_ID, 456, 170, line, kAlignRight);

  sketch.line(16, 544, 464, 541, 2, 6);
  sketch.hatch(30, 546, 420, 14, 9);

  const bool end = f.phase == 3;
  int heroX = 118;
  int enemyX = 362;
  if (f.phase == 1) {
    if (f.enemyTurn) {
      enemyX -= 80;
    } else {
      heroX += 80;
    }
  }
  const bool miss = f.phase == 2 && f.enemyTurn && (r.dodged || r.unseen);
  const bool own = f.phase == 2 && !f.enemyTurn && (r.asleep || r.slipped);
  if (miss) heroX -= 36;
  if (own && r.slipped) enemyX += 36;
  sketch.hero(heroX, 536, state.race, state.cls, end && !fightResult.won);
  sketch.monster(enemyX, 536, fightResult.chapter ? rw::Sketch::kWarden : fightResult.enemy, end && fightResult.won);

  if (f.phase == 1) {
    const int from = f.enemyTurn ? enemyX + 92 : heroX - 92;
    for (int k = 0; k < 3; ++k) sketch.line(from, 420 + k * 24, from + (f.enemyTurn ? 44 : -44), 420 + k * 24);
  }
  if (f.phase == 2) {
    if (own) {
      text(SKETCH_TITLE_FONT_ID, 240, 288, r.asleep ? "Du nickst ein ..." : "Weggehuscht!", kAlignCenter);
    } else if (miss) {
      text(SKETCH_TITLE_FONT_ID, 240, 288, r.unseen ? "Wo bist du?" : "Daneben!", kAlignCenter);
    } else {
      const bool big = !f.enemyTurn && (r.crit || r.heavy);
      const int at = f.enemyTurn ? 140 : 340;
      sketch.burst(at, 292, big ? 92 : 66);
      snprintf(line, sizeof(line), "-%d", f.enemyTurn ? r.taken : r.dealt);
      text(SKETCH_TITLE_FONT_ID, at, 292, line, kAlignCenter);
      if (big) text(SKETCH_TITLE_FONT_ID, 240, 206, r.heavy ? "Wuchtschlag!" : "Kritisch!", kAlignCenter);
    }
  }

  if (!end) {
    text(SMALL_FONT_ID, 240, 720, "Tippen überspringt", kAlignCenter);
    addHit(0, 0, 480, 800, Action::Skip);
    return;
  }
  sketch.card(60, 212, 360, 124);
  text(SKETCH_TITLE_FONT_ID, 240, 250, fightResult.won ? "Sieg!" : "Niederlage", kAlignCenter);
  if (fightResult.won) {
    snprintf(line, sizeof(line), "+ %d Münzen", fightResult.gold);
  } else {
    snprintf(line, sizeof(line), "%d Seiten lesen, dann geht es weiter", state.rest);
  }
  if (fightResult.won && fightResult.loot) {
    const size_t used = strlen(line);
    snprintf(line + used, sizeof(line) - used, " · %s", rw::itemName(fightResult.loot));
  }
  text(SMALL_FONT_ID, 240, 304, line, kAlignCenter);
  button(sketch, "Weiter", 140, 620, 200, 60, Action::CloseFight, 0, true);
  button(sketch, "Kampfprotokoll", 130, 700, 220, 48, Action::ShowLog, 0, false);
}

void RandweltActivity::drawLog(const rw::Sketch& sketch) {
  head(sketch, "Protokoll", foeName());
  sketch.card(24, 110, 420, 580);
  const int first = fightResult.rounds > 16 ? fightResult.rounds - 16 : 0;
  for (int i = first; i < fightResult.rounds; ++i) {
    const rw::Round& r = fightResult.round[i];
    const int y = 136 + (i - first) * 35;
    char tail[40] = "";
    if (r.unseen) {
      snprintf(tail, sizeof(tail), " · nicht gefunden");
    } else if (r.dodged) {
      snprintf(tail, sizeof(tail), " · ausgewichen");
    } else if (r.taken > 0) {
      snprintf(tail, sizeof(tail), " · er: %d", r.taken);
    }
    char line[96];
    if (r.asleep) {
      snprintf(line, sizeof(line), "%d.  Eingenickt%s", i + 1, tail);
    } else if (r.slipped) {
      snprintf(line, sizeof(line), "%d.  Weggehuscht%s", i + 1, tail);
    } else {
      snprintf(line, sizeof(line), "%d.  %s: %d%s%s", i + 1,
               r.heavy  ? "Wucht"
               : r.crit ? "Kritisch"
                        : "Du",
               r.dealt, tail, r.healed ? " · heilt" : "");
    }
    text(SMALL_FONT_ID, 42, y, line);
  }
  button(sketch, "Weiter", 140, 720, 200, 56, Action::CloseFight, 0, true);
}

void RandweltActivity::render(RenderLock&&) {
  renderer.clearScreen();
  hitCount = 0;
  const rw::Sketch sketch(renderer);
  const int shownFrame = frame;
  switch (screen) {
    case Screen::Create:
      drawCreate(sketch);
      break;
    case Screen::Tavern:
      drawTavern(sketch);
      break;
    case Screen::Report:
      drawReport(sketch);
      break;
    case Screen::Hero:
      drawHero(sketch);
      break;
    case Screen::Bag:
      drawBag(sketch);
      break;
    case Screen::Item:
      drawItem(sketch);
      break;
    case Screen::Cellar:
      drawCellar(sketch);
      break;
    case Screen::Fight:
      drawFight(sketch);
      break;
    case Screen::Log:
      drawLog(sketch);
      break;
  }
  // Am Kampfende ein gründlicher Bildaufbau gegen Geisterbilder.
  const bool fightOver = screen == Screen::Fight && frames[shownFrame].phase == 3;
  renderer.displayBuffer(fightOver ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  if (screen == Screen::Fight) {
    frameDrawnAt = millis();
    drawnFrame = shownFrame;
  }
}
