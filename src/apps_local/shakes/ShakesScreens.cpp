#include "ShakesScreens.h"

#include <cstdio>

#include "../ui/LocalI18n.h"

namespace shakesui {
namespace {

namespace fui = freeink::ui;

constexpr int16_t kSubtitleHeight = 32;

fui::TextStyle onPaper(fui::TextStyle style, const fui::TextAlign align) {
  style.align = align;
  style.color = fui::Color::Black;
  return style;
}

void chrome(toybox::Screen& screen, const char* title = "S&F") {
  fui::HeaderProps header;
  header.title = title;
  header.borderEdges = fui::EdgesNone;
  screen.header(header);
  toybox::headerRule(screen);
  screen.insetContent(fui::Insets{toybox::kGutter * 2, toybox::kMargin, toybox::kMargin, toybox::kMargin});
}

void button(toybox::Screen& screen, const char* label, const fui::ActionId action, const fui::Rect& where,
            const bool enabled = true) {
  fui::ButtonProps props;
  props.label = label;
  props.action = action;
  props.enabled = enabled;
  if (!enabled) props.styles = toybox::disabledButtonStyles();
  props.text = toybox::buttonText(screen.theme());
  screen.button(props, where);
}

void rule(toybox::Screen& screen, const int16_t weight = 1) {
  screen.target().fill(screen.takeTop(weight), fui::Paint::solid(fui::Color::Black));
}

void gap(toybox::Screen& screen, const int16_t height) { screen.takeTop(height); }

void line(toybox::Screen& screen, const char* text, const fui::TextStyle& style, const int16_t height,
          const fui::TextAlign align = fui::TextAlign::Left) {
  screen.target().text(screen.takeTop(height), text, onPaper(style, align));
}

// Platz am unteren Rand: `row` zählt Knopfreihen von unten.
fui::Rect bottomRow(toybox::Screen& screen, const int row, const int column, const int columns) {
  const fui::Rect safe = screen.frame().safeRect();
  const int width = (safe.width - toybox::kMargin * 2 - toybox::kGutter / 2 * (columns - 1)) / columns;
  const int left = safe.x + toybox::kMargin + column * (width + toybox::kGutter / 2);
  const int top = safe.bottom() - toybox::kMargin - (row + 1) * toybox::kPillHeight - row * toybox::kGutter;
  return fui::makeRect(static_cast<int16_t>(left), static_cast<int16_t>(top), static_cast<int16_t>(width),
                       toybox::kPillHeight);
}

// Die Zeilen der Seite, so hoch wie der freie Platz es erlaubt.
void rows(toybox::Screen& screen, const PageData& data, const int height) {
  if (data.count == 0) return;
  // Überschriften bekommen Luft nach oben, damit der Strich zu ihnen gehört.
  constexpr int kHeadingSpace = 10;
  int headings = 0;
  for (int i = 0; i < data.count; ++i) headings += data.lines[i].heading ? 1 : 0;
  int step = (height - headings * kHeadingSpace) / data.count;
  if (step > 40) step = 40;
  const fui::TextStyle& style = screen.theme().bodyText;
  for (int i = 0; i < data.count; ++i) {
    const Line& row = data.lines[i];
    if (row.heading) {
      const fui::Rect space = screen.takeTop(kHeadingSpace);
      screen.target().fill(fui::makeRect(space.x, static_cast<int16_t>(space.y + 4), space.width, 2),
                           fui::Paint::solid(fui::Color::Black));
    }
    const fui::Rect where = screen.takeTop(static_cast<int16_t>(step));
    screen.target().text(where, row.label, onPaper(style, fui::TextAlign::Left));
    screen.target().text(where, row.value, onPaper(style, fui::TextAlign::Right));
    if (row.tap > 0) {
      // Der Strich unter der Zeile zeigt, dass man sie antippen kann.
      screen.target().fill(fui::makeRect(where.x, static_cast<int16_t>(where.bottom() - 1), where.width, 1),
                           fui::Paint::solid(fui::Color::Black));
      screen.frame().hit(where, ActionItem, row.tap);
    }
  }
}

int remaining(toybox::Screen& screen, const int buttonRows) {
  const fui::Rect rest = screen.contentRect();
  const fui::Rect safe = screen.frame().safeRect();
  const int top = safe.bottom() - toybox::kMargin - buttonRows * (toybox::kPillHeight + toybox::kGutter);
  return top - rest.y;
}

// Reiterleiste unten: jeder Bereich ist einen Tipp entfernt.
void tabs(toybox::Screen& screen, const Page current) {
  fui::TabItem items[kPages];
  for (int i = 0; i < kPages; ++i) {
    items[i] = fui::tabItem(i, i == static_cast<int>(current), true, pageTab(static_cast<Page>(i)));
  }
  fui::TabBarProps props;
  props.tabs = items;
  props.count = kPages;
  props.action = ActionPage;
  // Breite nach Wortlänge, sonst wird "Taverne" abgeschnitten.
  props.layout = fui::TabBarLayout::ContentWidth;
  props.gap = 4;
  props.text = toybox::buttonText(screen.theme());
  props.text.color = fui::Color::Black;
  props.text.align = fui::TextAlign::Center;
  props.tabInset = fui::Insets{2, 1, 2, 1};
  props.contentInset = fui::Insets{0, 4, 0, 4};
  props.leadingInset = 12;
  props.tabStyles.normal.foreground = fui::Paint::solid(fui::Color::Black);
  props.tabStyles.selected.background = fui::Paint::solid(fui::Color::Black);
  props.tabStyles.selected.foreground = fui::Paint::solid(fui::Color::White);

  const fui::Rect safe = screen.frame().safeRect();
  const auto top = static_cast<int16_t>(safe.bottom() - toybox::kPillHeight - toybox::kGutter);
  screen.target().fill(fui::makeRect(safe.x, static_cast<int16_t>(top - 4), safe.width, 2),
                       fui::Paint::solid(fui::Color::Black));
  fui::tabBar(screen.frame(), fui::makeRect(safe.x, top, safe.width, toybox::kPillHeight), props);
}

// Die Angebote unter den Zeilen der Taverne.
void offers(toybox::Screen& screen, const PageModel::Offer* list) {
  for (int i = 0; i < 3; ++i) {
    const PageModel::Offer& offer = list[i];
    // Eine Karte je Auftrag: Knopf mit Titel, darunter der Lohn.
    gap(screen, toybox::kGutter);
    fui::ButtonProps props;
    props.label = offer.title;
    props.action = ActionQuest;
    props.value = static_cast<int16_t>(i + 1);
    props.enabled = offer.enabled;
    if (!offer.enabled) props.styles = toybox::disabledButtonStyles();
    props.text = toybox::buttonText(screen.theme());
    screen.button(props, screen.takeTop(toybox::kPillHeight));
    line(screen, offer.reward, screen.theme().bodyText, 36, fui::TextAlign::Center);
  }
}

}  // namespace

void buildConfirmScreen(toybox::Screen& screen, const ConfirmModel& model) {
  chrome(screen, model.title);
  rows(screen, *model.data, model.data->count * 44);
  if (model.label[0] != '\0') button(screen, model.label, model.action, bottomRow(screen, 1, 0, 1));
  button(screen, toybox::localize("BACK"), ActionBack, bottomRow(screen, 0, 0, 1));
}

void buildPageScreen(toybox::Screen& screen, const PageModel& model) {
  chrome(screen, pageTitle(model.page));
  line(screen, model.subtitle, screen.theme().smallText, kSubtitleHeight);
  gap(screen, toybox::kGutter);

  // Aktualisieren und Konto stehen nur auf der ersten und der letzten Seite,
  // die anderen brauchen den Platz für ihre Zeilen.
  const bool actions = model.page == Page::Now || model.page == Page::More;
  const bool tavern = model.page == Page::Tavern;
  if (tavern) {
    rows(screen, *model.data, model.data->count * 36);
    if (model.beer) {
      gap(screen, toybox::kGutter);
      button(screen, toybox::localize("BUY BEER"), ActionBeer, screen.takeTop(toybox::kPillHeight), model.beerEnabled);
    }
    if (model.offers != nullptr) offers(screen, model.offers);
  } else {
    if (model.hint != nullptr) line(screen, model.hint, screen.theme().smallText, kSubtitleHeight);
    rows(screen, *model.data, remaining(screen, actions || model.login || model.load ? 2 : 1));
  }
  if (model.load) button(screen, toybox::localize("REFRESH"), ActionRefresh, bottomRow(screen, 1, 0, 1));
  if (model.login) button(screen, toybox::localize("SIGN IN FOR ACTIONS"), ActionLogin, bottomRow(screen, 1, 0, 1));
  if (actions) {
    button(screen, toybox::localize("REFRESH"), ActionRefresh, bottomRow(screen, 1, 0, 2));
    button(screen, toybox::localize("ACCOUNT"), ActionAccount, bottomRow(screen, 1, 1, 2));
  }
  if (model.collect) button(screen, toybox::localize("COLLECT"), ActionCollect, bottomRow(screen, 1, 0, 1));
  tabs(screen, model.page);
}

void buildAccount(toybox::Screen& screen, const AccountModel& model) {
  chrome(screen);

  struct Field {
    const char* label;
    const char* value;
    fui::ActionId action;
  };
  const Field fields[] = {
      {toybox::localize("Server"), model.server, ActionServer},
      {toybox::localize("Character"), model.name, ActionName},
      {toybox::localize("Password"), model.hasPassword ? "********" : "", ActionPassword},
  };
  for (const Field& field : fields) {
    line(screen, field.label, screen.theme().smallText, 40);
    button(screen, field.value[0] != '\0' ? field.value : toybox::localize("Tap to enter"), field.action,
           screen.takeTop(toybox::kPillHeight));
    gap(screen, toybox::kGutter * 2);
  }
  // Zwei Zeilen statt eines Umbruchs: die Sitzung gilt nur auf einem Gerät.
  line(screen, toybox::localize("Signing in here signs you out"), screen.theme().smallText, kSubtitleHeight);
  line(screen, toybox::localize("in the browser and on the phone."), screen.theme().smallText, kSubtitleHeight);

  button(screen, model.paired ? toybox::localize("REMOVE PAIRING") : toybox::localize("PAIR AS READER"),
         model.paired ? ActionUnpair : ActionPair, bottomRow(screen, 1, 0, 1), model.paired || model.canPair);
  const fui::Rect safe = screen.frame().safeRect();
  button(screen, toybox::localize("SIGN IN"), ActionLogin,
         fui::makeRect(static_cast<int16_t>(safe.x + toybox::kMargin),
                       static_cast<int16_t>(safe.bottom() - toybox::kMargin - toybox::kPillHeight),
                       static_cast<int16_t>(safe.width - toybox::kMargin * 2), toybox::kPillHeight),
         model.canLogin);
}

void buildPair(toybox::Screen& screen, const PairModel& model) {
  chrome(screen, toybox::localize("Pairing"));
  const fui::TextStyle& body = screen.theme().bodyText;
  const char* hint = model.pending ? toybox::localize("Not confirmed yet.") : "";
  // Code groß in der Mitte, Anleitung darüber.
  line(screen, toybox::localize("In the game open"), body, 40, fui::TextAlign::Center);
  line(screen, toybox::localize("Settings, then Reader,"), body, 40, fui::TextAlign::Center);
  line(screen, toybox::localize("and enter this code:"), body, 40, fui::TextAlign::Center);
  gap(screen, 60);
  line(screen, model.code, screen.theme().titleText, 80, fui::TextAlign::Center);
  gap(screen, 40);
  line(screen, hint, screen.theme().smallText, 40, fui::TextAlign::Center);
  button(screen, toybox::localize("CHECK"), ActionPairCheck, bottomRow(screen, 1, 0, 1));
  button(screen, toybox::localize("CANCEL"), ActionUnpair, bottomRow(screen, 0, 0, 1));
}

void buildNotice(toybox::Screen& screen, const NoticeModel& model) {
  chrome(screen);
  line(screen, model.headline, screen.theme().titleText, 48);
  gap(screen, toybox::kGutter);

  fui::TextAreaProps detail;
  detail.text = model.detail;
  detail.style = screen.theme().bodyText;
  detail.style.align = fui::TextAlign::Left;
  detail.showCaret = false;
  screen.textArea(detail, 240);

  if (model.actionLabel != nullptr) {
    const fui::Rect safe = screen.frame().safeRect();
    button(screen, model.actionLabel, model.action,
           fui::makeRect(static_cast<int16_t>(safe.x + toybox::kMargin),
                         static_cast<int16_t>(safe.bottom() - toybox::kMargin - toybox::kPillHeight),
                         static_cast<int16_t>(safe.width - toybox::kMargin * 2), toybox::kPillHeight));
  }
}

}  // namespace shakesui
