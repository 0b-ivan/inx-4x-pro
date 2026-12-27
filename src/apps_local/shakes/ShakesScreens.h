#pragma once

// Bildschirme des S&F-Clients. Nur SDK und Tokens, keine Hardware.

#include "../ui/ToyboxScreen.h"
#include "ShakesFight.h"
#include "ShakesPages.h"

namespace shakesui {

enum : freeink::ui::ActionId {
  ActionRefresh = 1,
  ActionAccount,
  ActionLogin,
  ActionServer,
  ActionName,
  ActionPassword,
  ActionPage,   // Wert: Seitennummer
  ActionQuest,  // Wert: Auftrag 1 bis 3
  ActionAccept,
  ActionBeer,  // Nachfrage öffnen
  ActionBuyBeer,
  ActionForce,
  ActionCollect,
  ActionBack,
  ActionPair,       // Kopplung beginnen
  ActionPairCheck,  // wurde der Code eingegeben?
  ActionUnpair,
  ActionItem,  // Wert: Gegenstand 1 bis 15
  ActionMove,
  ActionFights,      // Liste der Kämpfe holen
  ActionFight,       // Wert: Zeile der Liste
  ActionFightNext,   // ein Schlag weiter
  ActionFightAgain,  // von vorn
  ActionFightEnd,
};

struct PageModel {
  const char* subtitle = "";  // Name und Alter des Stands
  Page page = Page::Now;
  const char* hint = nullptr;  // eine Zeile über den Zeilen
  bool load = false;           // Knopf, der die Liste holt
  const PageData* data = nullptr;
  // Taverne: die drei Angebote, leer wenn gerade keins angenommen werden kann.
  struct Offer {
    const char* title = "";   // "Auftrag 1: 5 min"
    const char* reward = "";  // "XP 1.000, Gold 4"
    bool enabled = false;     // reicht die Abenteuerlust?
  };
  const Offer* offers = nullptr;
  bool collect = false;  // ein fertiger Auftrag wartet
  bool beer = false;     // Bierknopf zeigen
  bool beerEnabled = false;
  bool login = false;   // gekoppelt, aber für Aktionen noch nicht angemeldet
  bool fights = false;  // Knopf zu den Kämpfen
};

// Nachfrage vor einer Aktion, die etwas ändert.
struct ConfirmModel {
  const char* title = "";
  const PageData* data = nullptr;
  const char* label = "";
  freeink::ui::ActionId action = freeink::ui::NO_ACTION;
};

struct AccountModel {
  const char* server = "";
  const char* name = "";
  bool hasPassword = false;
  bool canLogin = false;
  bool paired = false;
  bool canPair = false;
};

struct PairModel {
  const char* code = "";
  bool pending = false;  // beim letzten Nachsehen noch nicht bestätigt
};

struct NoticeModel {
  const char* headline = "";
  const char* detail = "";
  const char* actionLabel = nullptr;
  freeink::ui::ActionId action = freeink::ui::NO_ACTION;
};

struct FightModel {
  const char* title = "";
  const shakes::Frame* frame = nullptr;
  const PageData* loot = nullptr;        // nach dem letzten Schlag
  bool pictures = false;                 // Bilder auf der SD-Karte
  freeink::ui::Rect* sprites = nullptr;  // zwei Flächen für die Bilder, 0 eigene
};

void buildFightList(toybox::Screen& screen, const PageData& data);
void buildFight(toybox::Screen& screen, const FightModel& model);
void buildFightText(toybox::Screen& screen, const FightModel& model);
void buildPageScreen(toybox::Screen& screen, const PageModel& model);
void buildConfirmScreen(toybox::Screen& screen, const ConfirmModel& model);
void buildAccount(toybox::Screen& screen, const AccountModel& model);
void buildPair(toybox::Screen& screen, const PairModel& model);
void buildNotice(toybox::Screen& screen, const NoticeModel& model);

}  // namespace shakesui
