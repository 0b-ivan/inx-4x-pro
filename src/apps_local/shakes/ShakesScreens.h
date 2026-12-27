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
  ActionPage,  // Wert: Seitennummer
};

struct PageModel {
  const char* subtitle = "";  // Name und Alter des Stands
  Page page = Page::Now;
  const PageData* data = nullptr;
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
void buildAccount(toybox::Screen& screen, const AccountModel& model);
void buildNotice(toybox::Screen& screen, const NoticeModel& model);

}  // namespace shakesui
