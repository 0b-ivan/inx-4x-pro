#pragma once

// Bildschirme des S&F-Clients. Nur SDK und Tokens, keine Hardware.

#include "../ui/ToyboxScreen.h"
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
};

struct PageModel {
  const char* subtitle = "";  // Name und Alter des Stands
  Page page = Page::Now;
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
};

struct NoticeModel {
  const char* headline = "";
  const char* detail = "";
  const char* actionLabel = nullptr;
  freeink::ui::ActionId action = freeink::ui::NO_ACTION;
};

void buildPageScreen(toybox::Screen& screen, const PageModel& model);
void buildConfirmScreen(toybox::Screen& screen, const ConfirmModel& model);
void buildAccount(toybox::Screen& screen, const AccountModel& model);
void buildNotice(toybox::Screen& screen, const NoticeModel& model);

}  // namespace shakesui
