#pragma once
#include <string>
#include <vector>

#include "OpdsServerStore.h"
#include "activities/Activity.h"
#include "store/KavitaText.h"

/**
 * Bücher laden als Laden statt als Ordnerliste, für Kavita-Server.
 *
 * Gestöbert wird über Kavitas REST-Schnittstelle (der OPDS-Feed kann weder
 * sortieren noch filtern), geladen über den OPDS-Feed der Serie.
 */
class BookStoreActivity final : public Activity {
 public:
  BookStoreActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, OpdsServer server);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return true; }

 private:
  enum class View { HOME, BROWSE, MENU, PICK, BOOK, DOWNLOAD, MESSAGE };
  enum class Pending { NONE, HOME, BROWSE, BOOK, GENRES, AUTHORS, DOWNLOAD };
  enum class Action {
    BACK,
    SEARCH,
    OPEN_HERO,
    OPEN_FRESH,
    OPEN_REC,
    OPEN_TILE,
    BROWSE,
    OPEN_MENU,
    PREV,
    NEXT,
    SORT,
    GENRES,
    YEARS,
    AUTHOR,
    ALL,
    CATALOGS,
    PICK,
    DOWNLOAD,
    RETRY,
  };

  struct Book {
    int id = 0;
    std::string title;
    std::string author;
    std::string genres;
    std::string summary;
    int genreId = 0;
    int year = 0;
    bool detailed = false;
  };
  struct Choice {
    std::string label;
    int id = 0;
    int yearFrom = 0;
    int yearTo = 0;
  };
  struct Box {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    bool contains(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
  };
  struct Hit {
    Box box;
    Action action;
    int value;
  };
  struct CoverSlot {
    int id;
    Box box;
  };

  OpdsServer server;
  std::string base;
  std::string apiKey;
  std::string token;

  View view = View::HOME;
  View bookReturn = View::HOME;
  Pending pending = Pending::NONE;
  bool busy = false;
  std::string message;

  std::vector<Book> fresh;
  std::vector<Book> recommended;
  int hero = 0;

  std::vector<Book> tiles;
  kavita::Filter filter;
  kavita::Sort sort = kavita::Sort::NEW;
  int page = 1;
  int totalPages = 0;

  std::vector<Choice> choices;
  kavita::Filter::Kind pickKind = kavita::Filter::Kind::GENRE;
  int pickPage = 0;
  std::string authorQuery;

  Book book;
  int blurbPage = 0;
  int blurbPages = 1;

  size_t downloaded = 0;
  size_t downloadTotal = 0;
  bool cancelDownload = false;
  bool saved = false;

  std::vector<Hit> hits;
  std::vector<int> failedCovers;
  int coversSinceRepaint = 0;

  // Netz
  bool connect();
  bool api(const std::string& path, const char* postBody, std::string& out);
  bool fetchSeries(const kavita::Filter& what, kavita::Sort order, int pageNumber, int size, std::vector<Book>& out);
  bool fetchDetails(Book& target);
  std::vector<kavita::Person> searchPersons(const std::string& name);
  void loadHome();
  void loadRecommendations();
  void loadBrowse();
  void loadGenres();
  void loadAuthors();
  void download();
  void runPending();
  void fail(const char* text);
  void openWifi();

  // Cover
  std::vector<CoverSlot> visibleCovers() const;
  bool hasCover(const CoverSlot& slot) const;
  void fetchCover(const CoverSlot& slot);
  bool loadNextCover();
  void drawCover(int id, const std::string& title, const Box& box);

  // Bedienung und Zeichnen
  void handle(const Hit& hit);
  void back();
  void turn(int delta);
  void openBook(const Book& chosen);
  void startSearch();
  void startAuthorSearch();
  void text(int font, int x, int y, const std::string& value, int maxWidth, bool black = true);
  int paragraph(int font, int x, int y, const std::string& value, int width, int maxLines);
  void centered(int font, const Box& box, const std::string& value, bool black = true);
  void button(const Box& box, const std::string& label, Action action, int value = 0, bool filled = false);
  void header(const std::string& title, bool withSearch);
  void renderHome();
  void renderBrowse();
  void renderList();
  void renderBook();
};
