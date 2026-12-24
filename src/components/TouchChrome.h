#pragma once

// Gemeinsamer Zustand der Touch-Bedienung: was das Theme zuletzt gezeichnet hat
// und wie die Eingabe darauf reagiert. ActivityManager setzt ihn vor jedem
// Zeichnen zurück.
namespace touchchrome {

// „‹ Zurück“ oben links wurde gezeichnet.
inline bool headerBackShown = false;
// Vor drawList gesetzt: die Zeilen sind Dateinamen und bleiben unübersetzt.
inline bool literalRows = false;
// Vor drawHeader gesetzt: Bereichsstartseite, also kein „‹ Zurück“.
inline bool rootScreen = false;
// Zuletzt wurde mit Tasten navigiert: nur dann zeigen Listen die Auswahl.
inline bool keyNavigation = false;
// Die zuletzt gezeichnete Tastenleiste bot Auf/Ab an: dann blättert Wischen.
inline bool swipeScrolls = false;

// Zuletzt gezeichnete Liste; listRows == 0 heißt keine.
inline int listTop = 0;
inline int listRowStep = 0;
inline int listFirst = 0;
inline int listRows = 0;
inline int listPageItems = 1;

struct Capsule {
  int x = 0, y = 0, width = 0, height = 0;  // width == 0: nicht gezeichnet
  int button = -1;                          // MappedInputManager::Button, -1: die App fragt den Tipp selbst ab
  bool hidden = false;                      // durch eine Geste ersetzt: Trefferfläche ist tot
};
inline Capsule capsules[4];

inline void beginRender() {
  headerBackShown = false;
  rootScreen = false;
  literalRows = false;
  swipeScrolls = false;
  listRows = 0;
  listPageItems = 1;
  for (auto& capsule : capsules) capsule = Capsule{};
}

// Trefferfläche von „‹ Zurück“, ab der linken oberen Ecke.
inline constexpr int kBackWidth = 220;
inline constexpr int kBackHeight = 56;

inline bool backHit(int x, int y) { return headerBackShown && x >= 0 && x < kBackWidth && y >= 0 && y < kBackHeight; }

}  // namespace touchchrome
