#include "BookStoreActivity.h"

#include <ArduinoJson.h>
#include <Epub/converters/ImageDecoderFactory.h>
#include <Epub/converters/ImageToFramebufferDecoder.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <OpdsParser.h>
#include <OpdsStream.h>
#include <WebPGray.h>
#include <WiFi.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

#include "CrossPointSettings.h"
#include "DevMode.h"
#include "MappedInputManager.h"
#include "RecentBooksStore.h"
#include "SilentRestart.h"
#include "activities/RenderLock.h"
#include "activities/network/WifiSelectionActivity.h"
#include "activities/settings/OpdsFilterActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "fontIds.h"
#include "network/HttpDownloader.h"
#include "util/BookCacheUtils.h"
#include "util/CoverFormat.h"
#include "util/OpdsFilename.h"
#include "util/UrlUtils.h"

namespace {
constexpr char COVER_DIR[] = "/.crosspoint/covers";
constexpr int HERO_COUNT = 4;
constexpr int REC_COUNT = 4;
constexpr int TILES_PER_PAGE = 9;
constexpr int LIST_ROWS = 10;
constexpr int GENRE_LIMIT = 60;
constexpr size_t MAX_COVER_BYTES = 600 * 1024;
constexpr size_t MAX_RESPONSE_BYTES = 600 * 1024;

std::string coverPath(int id, int w, int h, const char* extension) {
  char path[64];
  snprintf(path, sizeof(path), "%s/%d_%dx%d%s", COVER_DIR, id, w, h, extension);
  return path;
}

bool sameText(const std::string& a, const std::string& b) {
  return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
           return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
         });
}

// "Carroll, Lewis" -> "Lewis Carroll"; Aufzählungen bleiben, wie sie sind.
std::string naturalName(const std::string& author) {
  const size_t comma = author.find(", ");
  if (comma == std::string::npos || author.find(' ') < comma) return author;
  return author.substr(comma + 2) + " " + author.substr(0, comma);
}

// Atkinson auf ein Bit und gepackt ablegen: Kopf Breite/Höhe, dann Zeilen.
bool writeDithered(const std::string& path, std::vector<uint8_t>& gray, int w, int h) {
  const int stride = (w + 7) / 8;
  std::vector<uint8_t> bits(static_cast<size_t>(stride) * h, 0);
  std::vector<int16_t> error(static_cast<size_t>(w) * 3, 0);
  for (int y = 0; y < h; ++y) {
    int16_t* row = &error[static_cast<size_t>(y % 3) * w];
    for (int x = 0; x < w; ++x) {
      const int value = gray[static_cast<size_t>(y) * w + x] + row[x];
      const int out = value < 128 ? 0 : 255;
      if (out == 0) bits[static_cast<size_t>(y) * stride + x / 8] |= 0x80 >> (x % 8);
      const int16_t e = static_cast<int16_t>((value - out) / 8);
      const auto spread = [&](int dx, int dy) {
        if (x + dx >= 0 && x + dx < w) error[static_cast<size_t>((y + dy) % 3) * w + x + dx] += e;
      };
      spread(1, 0);
      spread(2, 0);
      spread(-1, 1);
      spread(0, 1);
      spread(1, 1);
      spread(0, 2);
    }
    std::fill(row, row + w, 0);
  }
  HalFile file;
  if (!Storage.openFileForWrite("STORE", path.c_str(), file)) return false;
  const uint16_t head[2] = {static_cast<uint16_t>(w), static_cast<uint16_t>(h)};
  return file.write(head, sizeof(head)) == sizeof(head) && file.write(bits.data(), bits.size()) == bits.size();
}
// Überschriften: im Skizze-Design die kleine Handschrift, die große sprengt die Zeile.
int headingFont() { return GfxRenderer::isSketchStyle() ? SKETCH_SMALL_TITLE_FONT_ID : UI_LARGE_FONT_ID; }
}  // namespace

BookStoreActivity::BookStoreActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, OpdsServer server)
    : Activity("BookStore", renderer, mappedInput), server(std::move(server)) {}

void BookStoreActivity::onEnter() {
  Activity::onEnter();
  kavita::splitOpdsUrl(server.url, base, apiKey);
  Storage.mkdir("/.crosspoint");
  if (!Storage.exists(COVER_DIR)) Storage.mkdir(COVER_DIR);
  if (WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0)) {
    pending = Pending::HOME;
    requestUpdate();
  } else {
    openWifi();
  }
}

void BookStoreActivity::onExit() {
  Activity::onExit();
  // Wie im OPDS-Browser: nach dem Funk räumt nur ein Neustart den Speicher auf,
  // außer der Entwicklermodus hält die Verbindung.
  if (WiFi.getMode() != WIFI_MODE_NULL && !devmode::holdsRadio()) {
    WiFi.disconnect(false);
    delay(30);
    silentRestart();
  }
}

void BookStoreActivity::openWifi() {
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this](const ActivityResult& result) {
                           if (result.isCancelled) {
                             fail(tr(STR_WIFI_CONN_FAILED));
                           } else {
                             pending = Pending::HOME;
                           }
                         });
}

void BookStoreActivity::fail(const char* why) {
  RenderLock lock(*this);
  message = why;
  view = View::MESSAGE;
  requestUpdate();
}

// ---------------------------------------------------------------- Netz

bool BookStoreActivity::connect() {
  const std::string url =
      base + "/api/Plugin/authenticate?apiKey=" + kavita::urlEncode(apiKey) + "&pluginName=CrossPlay";
  std::string body;
  const bool ok = HttpDownloader::postJson(url, "{}", "", [&body](const uint8_t* data, size_t len) {
    if (body.size() + len > MAX_RESPONSE_BYTES) return false;
    body.append(reinterpret_cast<const char*>(data), len);
    return true;
  });
  if (!ok) return false;
  JsonDocument only;
  only["token"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, body, DeserializationOption::Filter(only))) return false;
  token = doc["token"] | "";
  return !token.empty();
}

bool BookStoreActivity::api(const std::string& path, const char* postBody, std::string& out) {
  for (int attempt = 0; attempt < 2; ++attempt) {
    if (token.empty() && !connect()) return false;
    out.clear();
    const auto collect = [&out](const uint8_t* data, size_t len) {
      if (out.size() + len > MAX_RESPONSE_BYTES) return false;
      out.append(reinterpret_cast<const char*>(data), len);
      return true;
    };
    const std::string url = base + path;
    const bool ok = postBody ? HttpDownloader::postJson(url, postBody, token, collect)
                             : HttpDownloader::fetchWithKey(url, collect, token);
    if (ok) return true;
    if (HttpDownloader::lastStatus() != 401) return false;
    token.clear();  // abgelaufen: einmal neu anmelden
  }
  return false;
}

bool BookStoreActivity::fetchSeries(const kavita::Filter& what, kavita::Sort order, int pageNumber, int size,
                                    std::vector<Book>& out) {
  const std::string path =
      "/api/Series/all-v2?PageNumber=" + std::to_string(pageNumber) + "&PageSize=" + std::to_string(size);
  std::string body;
  if (!api(path, kavita::filterBody(what, order).c_str(), body)) return false;
  JsonDocument only;
  only[0]["id"] = true;
  only[0]["name"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, body, DeserializationOption::Filter(only))) return false;
  out.clear();
  for (JsonObjectConst series : doc.as<JsonArrayConst>()) {
    Book entry;
    entry.id = series["id"] | 0;
    entry.title = series["name"] | "";
    if (entry.id > 0) out.push_back(std::move(entry));
  }
  return true;
}

bool BookStoreActivity::fetchDetails(Book& target) {
  std::string body;
  if (!api("/api/Series/metadata?seriesId=" + std::to_string(target.id), nullptr, body)) return false;
  JsonDocument only;
  only["summary"] = true;
  only["releaseYear"] = true;
  only["writers"][0]["name"] = true;
  only["genres"][0]["id"] = true;
  only["genres"][0]["title"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, body, DeserializationOption::Filter(only))) return false;
  target.summary = kavita::plainText(doc["summary"] | "");
  target.year = doc["releaseYear"] | 0;
  target.author = doc["writers"][0]["name"] | "";
  target.genreId = doc["genres"][0]["id"] | 0;
  target.genres.clear();
  int count = 0;
  for (JsonObjectConst genre : doc["genres"].as<JsonArrayConst>()) {
    if (count++ == 3) break;
    if (!target.genres.empty()) target.genres += " · ";
    target.genres += genre["title"] | "";
  }
  target.detailed = true;
  return true;
}

std::vector<kavita::Person> BookStoreActivity::searchPersons(const std::string& name) {
  std::vector<kavita::Person> persons;
  std::string body;
  if (!api("/api/Search/search?queryString=" + kavita::urlEncode(name), nullptr, body)) return persons;
  JsonDocument only;
  only["persons"][0]["id"] = true;
  only["persons"][0]["name"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, body, DeserializationOption::Filter(only))) return persons;
  for (JsonObjectConst p : doc["persons"].as<JsonArrayConst>()) {
    persons.push_back({p["id"] | 0, p["name"] | ""});
  }
  return persons;
}

void BookStoreActivity::loadHome() {
  std::vector<Book> newest;
  if (!fetchSeries(kavita::Filter{}, kavita::Sort::NEW, 1, HERO_COUNT, newest)) {
    const int status = HttpDownloader::lastStatus();
    fail(status == 401 || status == 403 ? tr(STR_AUTH_FAILED) : tr(STR_FETCH_FEED_FAILED));
    return;
  }
  if (!newest.empty()) fetchDetails(newest.front());
  {
    RenderLock lock(*this);
    fresh = std::move(newest);
    hero = 0;
    view = View::HOME;
  }
  requestUpdateAndWait();
  loadRecommendations();
}

// Erst Bücher desselben Autors wie zuletzt gelesen, dann dasselbe Genre.
void BookStoreActivity::loadRecommendations() {
  std::vector<RecentBook> read = RECENT_BOOKS.getBooks();
  if (read.size() > 3) read.resize(3);
  std::vector<Book> found;
  const auto add = [&](const std::vector<Book>& candidates, int limit) {
    int added = 0;
    for (const auto& candidate : candidates) {
      if (found.size() >= REC_COUNT || added >= limit) return;
      const bool known = std::any_of(read.begin(), read.end(),
                                     [&](const RecentBook& r) { return sameText(r.title, candidate.title); }) ||
                         std::any_of(found.begin(), found.end(), [&](const Book& b) { return b.id == candidate.id; }) ||
                         std::any_of(fresh.begin(), fresh.end(), [&](const Book& b) { return b.id == candidate.id; });
      if (known) continue;
      found.push_back(candidate);
      ++added;
    }
  };

  for (const auto& r : read) {
    if (found.size() >= REC_COUNT || r.author.empty()) continue;
    const std::string name = naturalName(r.author);
    kavita::Filter by;
    by.kind = kavita::Filter::Kind::WRITER;
    by.id = kavita::pickPerson(searchPersons(name), name);
    if (by.id == 0) continue;
    std::vector<Book> candidates;
    if (fetchSeries(by, kavita::Sort::YEAR, 1, 8, candidates)) add(candidates, 2);
  }

  for (const auto& r : read) {
    if (found.size() >= REC_COUNT || r.title.empty()) continue;
    std::string body;
    if (!api("/api/Search/search?queryString=" + kavita::urlEncode(r.title), nullptr, body)) continue;
    JsonDocument only;
    only["series"][0]["seriesId"] = true;
    JsonDocument doc;
    if (deserializeJson(doc, body, DeserializationOption::Filter(only))) continue;
    Book own;
    own.id = doc["series"][0]["seriesId"] | 0;
    if (own.id == 0 || !fetchDetails(own) || own.genreId == 0) continue;
    kavita::Filter like;
    like.kind = kavita::Filter::Kind::GENRE;
    like.id = own.genreId;
    std::vector<Book> candidates;
    if (fetchSeries(like, kavita::Sort::RANDOM, 1, 8, candidates)) add(candidates, REC_COUNT);
  }

  RenderLock lock(*this);
  recommended = std::move(found);
  requestUpdate();
}

void BookStoreActivity::loadBrowse() {
  std::vector<Book> next;
  if (!fetchSeries(filter, sort, page, TILES_PER_PAGE, next)) {
    fail(tr(STR_FETCH_FEED_FAILED));
    return;
  }
  int pages = 0;
  JsonDocument pagination;
  if (!deserializeJson(pagination, HttpDownloader::lastPagination())) pages = pagination["totalPages"] | 0;
  RenderLock lock(*this);
  tiles = std::move(next);
  totalPages = pages;
  view = View::BROWSE;
  requestUpdate();
}

void BookStoreActivity::loadGenres() {
  std::string body;
  if (!api("/api/Metadata/genres-with-counts?PageNumber=1&PageSize=5000", "{}", body)) {
    fail(tr(STR_FETCH_FEED_FAILED));
    return;
  }
  JsonDocument only;
  only[0]["id"] = true;
  only[0]["title"] = true;
  only[0]["seriesCount"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, body, DeserializationOption::Filter(only))) {
    fail(tr(STR_FETCH_FEED_FAILED));
    return;
  }
  // Tausende Genres, die meisten Müll: nur die großen.
  std::vector<std::pair<int, JsonObjectConst>> ranked;
  for (JsonObjectConst g : doc.as<JsonArrayConst>()) ranked.emplace_back(g["seriesCount"] | 0, g);
  std::stable_sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
  std::vector<Choice> list;
  for (const auto& entry : ranked) {
    if (static_cast<int>(list.size()) >= GENRE_LIMIT) break;
    Choice choice;
    choice.id = entry.second["id"] | 0;
    choice.label = entry.second["title"] | "";
    if (!choice.label.empty()) {
      choice.label[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(choice.label[0])));
      list.push_back(std::move(choice));
    }
  }
  RenderLock lock(*this);
  choices = std::move(list);
  pickKind = kavita::Filter::Kind::GENRE;
  pickPage = 0;
  view = View::PICK;
  requestUpdate();
}

void BookStoreActivity::loadAuthors() {
  std::vector<Choice> list;
  for (const auto& person : searchPersons(authorQuery)) {
    list.push_back({person.name, person.id, 0, 0});
  }
  RenderLock lock(*this);
  choices = std::move(list);
  pickKind = kavita::Filter::Kind::WRITER;
  pickPage = 0;
  view = View::PICK;
  requestUpdate();
}

void BookStoreActivity::download() {
  {
    RenderLock lock(*this);
    view = View::DOWNLOAD;
    downloaded = downloadTotal = 0;
    cancelDownload = false;
  }
  requestUpdateAndWait();

  const std::string feedUrl = UrlUtils::buildUrl(server.url, "series/" + std::to_string(book.id));
  OpdsParser parser;
  {
    OpdsParserStream stream{parser};
    if (!HttpDownloader::fetchUrl(feedUrl, stream, server.username, server.password)) {
      fail(tr(STR_DOWNLOAD_FAILED));
      return;
    }
  }
  const std::vector<OpdsEntry> parts = parser.getBooks();
  if (parts.empty()) {
    fail(tr(STR_DOWNLOAD_FAILED));
    return;
  }

  const char* folder = SETTINGS.opdsDownloadFolder;
  bool haveFolder = folder[0] != '\0';
  if (haveFolder && !Storage.exists(folder) && !Storage.mkdir(folder)) haveFolder = false;

  // Eine Serie kann mehrere Bände haben: alle laden.
  for (const auto& part : parts) {
    const std::string title = parts.size() == 1 ? book.title : part.title;
    std::string filename = haveFolder ? folder : "";
    filename += '/';
    filename += opdsBookFilename(book.author, title, static_cast<OpdsFilenameFormat>(SETTINGS.opdsFilenameFormat));
    unsigned long lastRepaint = 0;
    const auto result = HttpDownloader::downloadToFile(
        UrlUtils::buildUrl(feedUrl, part.href), filename,
        [this, &lastRepaint](size_t done, size_t total) {
          downloaded = done;
          downloadTotal = total;
          // loop() steht während des Ladens, also hier auf Abbruch hören.
          mappedInput.update();
          if (mappedInput.wasReleased(MappedInputManager::Button::Back) || mappedInput.wasHomeGesture()) {
            cancelDownload = true;
          }
          if (millis() - lastRepaint > 3000) {
            lastRepaint = millis();
            requestUpdate(true);
          }
        },
        &cancelDownload, server.username, server.password);
    if (result == HttpDownloader::OK) {
      clearBookCache(filename);
    } else if (result == HttpDownloader::ABORTED) {
      break;
    } else {
      fail(tr(STR_DOWNLOAD_FAILED));
      return;
    }
  }
  RenderLock lock(*this);
  saved = !cancelDownload;
  view = View::BOOK;
  requestUpdate();
}

void BookStoreActivity::runPending() {
  const Pending task = pending;
  pending = Pending::NONE;
  {
    RenderLock lock(*this);
    busy = true;
  }
  requestUpdateAndWait();
  busy = false;
  switch (task) {
    case Pending::HOME:
      loadHome();
      break;
    case Pending::BROWSE:
      loadBrowse();
      break;
    case Pending::BOOK: {
      Book detailed = book;
      fetchDetails(detailed);
      RenderLock lock(*this);
      book = std::move(detailed);
      view = View::BOOK;
      break;
    }
    case Pending::GENRES:
      loadGenres();
      break;
    case Pending::AUTHORS:
      loadAuthors();
      break;
    case Pending::DOWNLOAD:
      download();
      break;
    case Pending::NONE:
      break;
  }
  requestUpdate();
}

// ---------------------------------------------------------------- Cover

std::vector<BookStoreActivity::CoverSlot> BookStoreActivity::visibleCovers() const {
  std::vector<CoverSlot> slots;
  const int width = renderer.getScreenWidth();
  if (view == View::HOME) {
    if (hero < static_cast<int>(fresh.size())) slots.push_back({fresh[hero].id, {32, 134, 176, 268}});
    const auto& row = recommended;
    for (int i = 0; i < static_cast<int>(row.size()) && i < REC_COUNT; ++i) {
      slots.push_back({row[i].id, {22 + i * ((width - 44) / 4), 484, 98, 146}});
    }
  } else if (view == View::BROWSE) {
    for (int i = 0; i < static_cast<int>(tiles.size()); ++i) {
      slots.push_back({tiles[i].id, {22 + (i % 3) * ((width - 28) / 3), 144 + (i / 3) * 204, 126, 168}});
    }
  } else if (view == View::BOOK) {
    slots.push_back({book.id, {30, 94, 184, 276}});
  }
  return slots;
}

bool BookStoreActivity::hasCover(const CoverSlot& slot) const {
  for (const char* extension : {".1b", ".jpg", ".png", ".bmp"}) {
    if (Storage.exists(coverPath(slot.id, slot.box.w, slot.box.h, extension).c_str())) return true;
  }
  return false;
}

void BookStoreActivity::fetchCover(const CoverSlot& slot) {
  const std::string temp = std::string(COVER_DIR) + "/laden.tmp";
  const std::string url =
      base + "/api/Image/series-cover?seriesId=" + std::to_string(slot.id) + "&apiKey=" + kavita::urlEncode(apiKey);
  bool ok = false;
  if (HttpDownloader::downloadToFile(url, temp) == HttpDownloader::OK) {
    std::vector<uint8_t> raw;
    {
      HalFile file;
      if (Storage.openFileForRead("STORE", temp.c_str(), file)) {
        const size_t size = file.size();
        if (size >= 12 && size <= MAX_COVER_BYTES) {
          raw.resize(size);
          if (file.read(raw.data(), size) != static_cast<int>(size)) raw.clear();
        }
      }
    }
    if (raw.size() >= 12 && std::memcmp(raw.data(), "RIFF", 4) == 0 && std::memcmp(raw.data() + 8, "WEBP", 4) == 0) {
      std::vector<uint8_t> gray;
      int w = 0;
      int h = 0;
      ok = webpToGray(raw.data(), raw.size(), slot.box.w, slot.box.h, gray, w, h) &&
           writeDithered(coverPath(slot.id, slot.box.w, slot.box.h, ".1b"), gray, w, h);
    } else if (const char* extension = coverExtensionFor(raw.data(), raw.size())) {
      // JPEG, PNG, BMP zeichnet der Decoder des Readers direkt.
      ok = Storage.rename(temp.c_str(), coverPath(slot.id, slot.box.w, slot.box.h, extension).c_str());
    }
  }
  Storage.remove(temp.c_str());
  if (!ok) failedCovers.push_back(slot.id);
}

bool BookStoreActivity::loadNextCover() {
  std::vector<CoverSlot> slots;
  {
    RenderLock lock(*this);
    slots = visibleCovers();
  }
  for (const auto& slot : slots) {
    if (std::find(failedCovers.begin(), failedCovers.end(), slot.id) != failedCovers.end() || hasCover(slot)) continue;
    fetchCover(slot);
    ++coversSinceRepaint;
    return true;
  }
  return false;
}

void BookStoreActivity::drawCover(int id, const std::string& title, const Box& box) {
  const std::string packed = coverPath(id, box.w, box.h, ".1b");
  if (Storage.exists(packed.c_str())) {
    HalFile file;
    uint16_t size[2] = {0, 0};
    if (Storage.openFileForRead("STORE", packed.c_str(), file) && file.read(size, sizeof(size)) == sizeof(size) &&
        size[0] <= box.w && size[1] <= box.h && size[0] > 0) {
      const int stride = (size[0] + 7) / 8;
      std::vector<uint8_t> row(stride);
      const int x0 = box.x + (box.w - size[0]) / 2;
      const int y0 = box.y + (box.h - size[1]) / 2;
      for (int y = 0; y < size[1] && file.read(row.data(), stride) == stride; ++y) {
        for (int x = 0; x < size[0]; ++x) {
          if (row[x / 8] & (0x80 >> (x % 8))) renderer.drawPixel(x0 + x, y0 + y, true);
        }
      }
      renderer.drawRect(x0, y0, size[0], size[1]);
      return;
    }
  }
  for (const char* extension : {".jpg", ".png"}) {
    const std::string path = coverPath(id, box.w, box.h, extension);
    if (!Storage.exists(path.c_str()) || !ImageDecoderFactory::isFormatSupported(path)) continue;
    RenderConfig config;
    config.x = box.x;
    config.y = box.y;
    config.maxWidth = box.w;
    config.maxHeight = box.h;
    config.useGrayscale = false;
    config.useDithering = true;
    if (ImageDecoderFactory::getDecoder(path)->decodeToFramebuffer(path, renderer, config)) return;
  }
  // Platzhalter mit Titel, bis das Cover da ist oder wenn es keines gibt.
  renderer.drawRect(box.x, box.y, box.w, box.h);
  paragraph(UI_10_FONT_ID, box.x + 8, box.y + 12, title, box.w - 16, 4);
}

// ---------------------------------------------------------------- Bedienung

void BookStoreActivity::openBook(const Book& chosen) {
  {
    RenderLock lock(*this);
    bookReturn = view;
    book = chosen;
    blurbPage = 0;
    saved = false;
  }
  if (book.detailed) {
    RenderLock lock(*this);
    view = View::BOOK;
    requestUpdate();
  } else {
    pending = Pending::BOOK;
  }
}

void BookStoreActivity::startSearch() {
  startActivityForResult(std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_SEARCH)),
                         [this](const ActivityResult& result) {
                           if (result.isCancelled) return;
                           const auto& entered = std::get<KeyboardResult>(result.data).text;
                           if (entered.empty()) return;
                           filter = kavita::Filter{};
                           filter.kind = kavita::Filter::Kind::NAME;
                           filter.text = entered;
                           filter.label = entered;
                           sort = kavita::Sort::TITLE;
                           page = 1;
                           pending = Pending::BROWSE;
                         });
}

void BookStoreActivity::startAuthorSearch() {
  startActivityForResult(std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_STORE_AUTHOR)),
                         [this](const ActivityResult& result) {
                           if (result.isCancelled) return;
                           authorQuery = std::get<KeyboardResult>(result.data).text;
                           if (!authorQuery.empty()) pending = Pending::AUTHORS;
                         });
}

void BookStoreActivity::back() {
  RenderLock lock(*this);
  switch (view) {
    case View::HOME:
      lock.unlock();
      onGoHome();
      return;
    case View::BROWSE:
      view = View::HOME;
      break;
    case View::MENU:
      view = View::BROWSE;
      break;
    case View::PICK:
      view = View::MENU;
      break;
    case View::BOOK:
      view = bookReturn;
      break;
    case View::MESSAGE:
      lock.unlock();
      onGoHome();
      return;
    case View::DOWNLOAD:
      return;
  }
  requestUpdate();
}

void BookStoreActivity::turn(int delta) {
  if (view == View::HOME) {
    const int count = static_cast<int>(fresh.size());
    if (count < 2) return;
    int next = 0;
    {
      RenderLock lock(*this);
      hero = (hero + delta + count) % count;
      next = hero;
    }
    if (!fresh[next].detailed) {
      Book detailed = fresh[next];
      fetchDetails(detailed);
      RenderLock lock(*this);
      fresh[next] = std::move(detailed);
    }
    requestUpdate();
  } else if (view == View::BROWSE) {
    const int next = page + delta;
    const bool more = totalPages > 0 ? next <= totalPages : delta < 0 || static_cast<int>(tiles.size()) == TILES_PER_PAGE;
    if (next < 1 || !more) return;
    page = next;
    pending = Pending::BROWSE;
  } else if (view == View::PICK) {
    const int pages = std::max(1, (static_cast<int>(choices.size()) + LIST_ROWS - 1) / LIST_ROWS);
    RenderLock lock(*this);
    pickPage = std::clamp(pickPage + delta, 0, pages - 1);
    requestUpdate();
  } else if (view == View::BOOK) {
    RenderLock lock(*this);
    blurbPage = std::clamp(blurbPage + delta, 0, blurbPages - 1);
    requestUpdate();
  }
}

void BookStoreActivity::handle(const Hit& hit) {
  const auto show = [this](View next) {
    RenderLock lock(*this);
    view = next;
    requestUpdate();
  };
  const auto browse = [this]() {
    page = 1;
    pending = Pending::BROWSE;
  };
  switch (hit.action) {
    case Action::BACK:
      back();
      break;
    case Action::SEARCH:
      startSearch();
      break;
    case Action::OPEN_HERO:
    case Action::OPEN_FRESH:
      if (hit.value < static_cast<int>(fresh.size())) openBook(fresh[hit.value]);
      break;
    case Action::OPEN_REC:
      if (hit.value < static_cast<int>(recommended.size())) openBook(recommended[hit.value]);
      break;
    case Action::OPEN_TILE:
      if (hit.value < static_cast<int>(tiles.size())) openBook(tiles[hit.value]);
      break;
    case Action::BROWSE:
      filter = kavita::Filter{};
      sort = kavita::Sort::NEW;
      browse();
      break;
    case Action::OPEN_MENU:
      show(View::MENU);
      break;
    case Action::PREV:
      turn(-1);
      break;
    case Action::NEXT:
      turn(1);
      break;
    case Action::SORT:
      sort = static_cast<kavita::Sort>(hit.value);
      browse();
      break;
    case Action::GENRES:
      pending = Pending::GENRES;
      break;
    case Action::YEARS: {
      RenderLock lock(*this);
      choices = {{"2025 –", 0, 2025, 2999},      {"2020 – 2024", 0, 2020, 2024}, {"2015 – 2019", 0, 2015, 2019},
                 {"2010 – 2014", 0, 2010, 2014}, {"2000 – 2009", 0, 2000, 2009}, {"1980 – 1999", 0, 1980, 1999},
                 {"– 1979", 0, 1, 1979}};
      pickKind = kavita::Filter::Kind::YEARS;
      pickPage = 0;
      view = View::PICK;
      requestUpdate();
      break;
    }
    case Action::AUTHOR:
      startAuthorSearch();
      break;
    case Action::ALL:
      filter = kavita::Filter{};
      browse();
      break;
    case Action::CATALOGS:
      startActivityForResult(
          std::make_unique<OpdsFilterActivity>(renderer, mappedInput), [this](const ActivityResult&) {
            const auto& servers = OPDS_STORE.getServers();
            const size_t index = SETTINGS.opdsLastServer < servers.size() ? SETTINGS.opdsLastServer : 0;
            if (!servers.empty() && servers[index].url != server.url) activityManager.goToBrowser();
          });
      break;
    case Action::PICK: {
      if (hit.value >= static_cast<int>(choices.size())) break;
      const Choice& choice = choices[hit.value];
      filter = kavita::Filter{};
      filter.kind = pickKind;
      filter.id = choice.id;
      filter.yearFrom = choice.yearFrom;
      filter.yearTo = choice.yearTo;
      filter.label = choice.label;
      browse();
      break;
    }
    case Action::DOWNLOAD:
      pending = Pending::DOWNLOAD;
      break;
    case Action::RETRY:
      token.clear();
      show(View::HOME);
      if (WiFi.status() == WL_CONNECTED) {
        pending = Pending::HOME;
      } else {
        openWifi();
      }
      break;
  }
}

void BookStoreActivity::loop() {
  if (pending != Pending::NONE) {
    runPending();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    back();
    return;
  }
  int x = 0;
  int y = 0;
  if (mappedInput.wasScreenTapped(x, y)) {
    Hit hit{};
    bool found = false;
    {
      RenderLock lock(*this);
      for (const auto& candidate : hits) {
        if (candidate.box.contains(x, y)) {
          hit = candidate;
          found = true;
          break;
        }
      }
    }
    if (found) handle(hit);
    return;
  }
  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Left || swipe == MappedInputManager::SwipeDir::Up) {
    turn(1);
    return;
  }
  if (swipe == MappedInputManager::SwipeDir::Right || swipe == MappedInputManager::SwipeDir::Down) {
    turn(-1);
    return;
  }
  // Ein Cover je Durchlauf, damit Tipps dazwischen ankommen. Neu gezeichnet wird
  // nach je drei und am Ende: jedes Bild kostet einen Panel-Refresh.
  const bool loaded = loadNextCover();
  if (coversSinceRepaint >= 3 || (!loaded && coversSinceRepaint > 0)) {
    coversSinceRepaint = 0;
    requestUpdate();
  }
}

// ---------------------------------------------------------------- Zeichnen

void BookStoreActivity::text(int font, int x, int y, const std::string& value, int maxWidth, bool black) {
  renderer.drawText(font, x, y, renderer.truncatedText(font, value.c_str(), maxWidth).c_str(), black);
}

int BookStoreActivity::paragraph(int font, int x, int y, const std::string& value, int width, int maxLines) {
  const int height = renderer.getLineHeight(font);
  for (const auto& line : renderer.wrappedText(font, value.c_str(), width, maxLines)) {
    renderer.drawText(font, x, y, line.c_str(), true);
    y += height;
  }
  return y;
}

void BookStoreActivity::centered(int font, const Box& box, const std::string& value, bool black) {
  const std::string shown = renderer.truncatedText(font, value.c_str(), box.w - 8);
  renderer.drawText(font, box.x + (box.w - renderer.getTextWidth(font, shown.c_str())) / 2,
                    box.y + (box.h - renderer.getLineHeight(font)) / 2, shown.c_str(), black);
}

void BookStoreActivity::button(const Box& box, const std::string& label, Action action, int value, bool filled) {
  if (filled) {
    renderer.fillRect(box.x, box.y, box.w, box.h);
  } else {
    renderer.drawRect(box.x, box.y, box.w, box.h);
  }
  centered(UI_12_FONT_ID, box, label, !filled);
  hits.push_back({box, action, value});
}

void BookStoreActivity::header(const std::string& title, bool withSearch) {
  const int width = renderer.getScreenWidth();
  centered(headingFont(), {96, 8, width - 192, 56}, title);
  centered(headingFont(), {8, 8, 56, 56}, "‹");
  hits.push_back({{0, 0, 96, 72}, Action::BACK, 0});
  if (withSearch) {
    centered(UI_12_FONT_ID, {width - 96, 8, 88, 56}, tr(STR_SEARCH));
    hits.push_back({{width - 96, 0, 96, 72}, Action::SEARCH, 0});
  }
  renderer.drawLine(0, 72, width, 72);
}

void BookStoreActivity::renderHome() {
  const int width = renderer.getScreenWidth();
  header(server.name.empty() ? tr(STR_OPDS_BROWSER) : server.name, true);
  text(headingFont(), 22, 78, tr(STR_STORE_NEW), width - 44);
  if (hero < static_cast<int>(fresh.size())) {
    const Book& front = fresh[hero];
    renderer.drawRect(20, 124, width - 40, 288);
    drawCover(front.id, front.title, {32, 134, 176, 268});
    const int x = 222;
    const int textWidth = width - x - 30;
    int y = paragraph(headingFont(), x, 136, front.title, textWidth, 3) + 4;
    text(UI_12_FONT_ID, x, y, front.author, textWidth);
    y += renderer.getLineHeight(UI_12_FONT_ID) + 10;
    const std::string blurb = front.summary.empty() ? front.genres : front.summary;
    const int lines = std::max(0, (402 - y) / renderer.getLineHeight(UI_10_FONT_ID));
    if (lines > 0) paragraph(UI_10_FONT_ID, x, y, blurb, textWidth, lines);
    hits.push_back({{20, 124, width - 40, 288}, Action::OPEN_HERO, hero});
    const int count = static_cast<int>(fresh.size());
    for (int i = 0; i < count; ++i) {
      const int dot = width / 2 - count * 12 + i * 24 + 8;
      if (i == hero) {
        renderer.fillRect(dot, 420, 10, 10);
      } else {
        renderer.drawRect(dot, 420, 10, 10);
      }
    }
    hits.push_back({{0, 408, width / 2, 34}, Action::PREV, 0});
    hits.push_back({{width / 2, 408, width / 2, 34}, Action::NEXT, 0});
  }
  if (!recommended.empty()) {
    text(headingFont(), 22, 436, tr(STR_STORE_FOR_YOU), width - 44);
    const auto slots = visibleCovers();
    for (int i = 0; i < static_cast<int>(recommended.size()) && i < REC_COUNT; ++i) {
      const Box box = slots[slots.size() - std::min<size_t>(recommended.size(), REC_COUNT) + i].box;
      drawCover(recommended[i].id, recommended[i].title, box);
      paragraph(UI_10_FONT_ID, box.x, box.y + box.h + 4, recommended[i].title, box.w, 2);
      hits.push_back({{box.x, box.y, box.w, box.h + 50}, Action::OPEN_REC, i});
    }
  }
  button({20, 696, width - 40, 62}, tr(STR_STORE_BROWSE), Action::BROWSE);
}

void BookStoreActivity::renderBrowse() {
  const int width = renderer.getScreenWidth();
  header(tr(STR_STORE_LIBRARY), true);
  const char* order = sort == kavita::Sort::TITLE  ? tr(STR_STORE_SORT_TITLE)
                      : sort == kavita::Sort::YEAR ? tr(STR_STORE_SORT_YEAR)
                                                   : tr(STR_STORE_SORT_NEW);
  // Mit Filter steht er vorn, sonst schneidet die Taste ihn ab.
  const std::string label =
      filter.label.empty() ? std::string(tr(STR_STORE_SORT)) + ": " + order : filter.label + " · " + order;
  button({20, 84, width - 40, 46}, label, Action::OPEN_MENU);
  if (tiles.empty()) {
    centered(UI_12_FONT_ID, {0, 300, width, 60}, tr(STR_NO_ENTRIES));
  }
  const auto slots = visibleCovers();
  for (int i = 0; i < static_cast<int>(tiles.size()) && i < static_cast<int>(slots.size()); ++i) {
    const Box box = slots[i].box;
    drawCover(tiles[i].id, tiles[i].title, box);
    text(UI_10_FONT_ID, box.x, box.y + box.h + 4, tiles[i].title, box.w);
    hits.push_back({{box.x, box.y, box.w, box.h + 30}, Action::OPEN_TILE, i});
  }
  std::string position = std::to_string(page);
  if (totalPages > 0) position += " / " + std::to_string(totalPages);
  centered(UI_12_FONT_ID, {0, 756, width, 40}, position);
  if (page > 1) button({20, 756, 110, 40}, "‹", Action::PREV);
  if (totalPages > 0 ? page < totalPages : static_cast<int>(tiles.size()) == TILES_PER_PAGE) {
    button({width - 130, 756, 110, 40}, "›", Action::NEXT);
  }
}

// Sortiermenü und Auswahllisten.
void BookStoreActivity::renderList() {
  const int width = renderer.getScreenWidth();
  int y = 88;
  const auto row = [&](const std::string& label, Action action, int value, bool marked) {
    button({20, y, width - 40, 58}, label, action, value, marked);
    y += 66;
  };
  if (view == View::MENU) {
    header(tr(STR_STORE_SORT), false);
    row(tr(STR_STORE_SORT_NEW), Action::SORT, static_cast<int>(kavita::Sort::NEW), sort == kavita::Sort::NEW);
    row(tr(STR_STORE_SORT_TITLE), Action::SORT, static_cast<int>(kavita::Sort::TITLE), sort == kavita::Sort::TITLE);
    row(tr(STR_STORE_SORT_YEAR), Action::SORT, static_cast<int>(kavita::Sort::YEAR), sort == kavita::Sort::YEAR);
    y += 16;
    row(std::string(tr(STR_STORE_GENRE)) + " …", Action::GENRES, 0, filter.kind == kavita::Filter::Kind::GENRE);
    row(std::string(tr(STR_STORE_YEAR)) + " …", Action::YEARS, 0, filter.kind == kavita::Filter::Kind::YEARS);
    row(std::string(tr(STR_STORE_AUTHOR)) + " …", Action::AUTHOR, 0, filter.kind == kavita::Filter::Kind::WRITER);
    row(tr(STR_STORE_ALL), Action::ALL, 0, false);
    y += 16;
    row(tr(STR_STORE_CATALOGS), Action::CATALOGS, 0, false);
    return;
  }
  header(pickKind == kavita::Filter::Kind::GENRE   ? tr(STR_STORE_GENRE)
         : pickKind == kavita::Filter::Kind::YEARS ? tr(STR_STORE_YEAR)
                                                   : tr(STR_STORE_AUTHOR),
         false);
  if (choices.empty()) centered(UI_12_FONT_ID, {0, 300, width, 60}, tr(STR_NO_ENTRIES));
  for (int i = pickPage * LIST_ROWS; i < static_cast<int>(choices.size()) && i < (pickPage + 1) * LIST_ROWS; ++i) {
    row(choices[i].label, Action::PICK, i, false);
  }
  const int pages = std::max(1, (static_cast<int>(choices.size()) + LIST_ROWS - 1) / LIST_ROWS);
  if (pages > 1) {
    centered(UI_12_FONT_ID, {0, 752, width, 44}, std::to_string(pickPage + 1) + " / " + std::to_string(pages));
    if (pickPage > 0) button({20, 752, 110, 44}, "‹", Action::PREV);
    if (pickPage + 1 < pages) button({width - 130, 752, 110, 44}, "›", Action::NEXT);
  }
}

void BookStoreActivity::renderBook() {
  const int width = renderer.getScreenWidth();
  header("", false);
  drawCover(book.id, book.title, {30, 94, 184, 276});
  const int x = 236;
  const int textWidth = width - x - 20;
  int y = paragraph(headingFont(), x, 94, book.title, textWidth, 4) + 6;
  y = paragraph(UI_12_FONT_ID, x, y, book.author, textWidth, 2) + 8;
  if (book.year > 0) {
    text(UI_10_FONT_ID, x, y, std::to_string(book.year), textWidth);
    y += renderer.getLineHeight(UI_10_FONT_ID);
  }
  paragraph(UI_10_FONT_ID, x, y, book.genres, textWidth, 2);
  if (saved) {
    renderer.drawRect(x, 312, textWidth, 58);
    centered(UI_12_FONT_ID, {x, 312, textWidth, 58}, tr(STR_STORE_SAVED));
  } else {
    button({x, 312, textWidth, 58}, tr(STR_DOWNLOAD), Action::DOWNLOAD, 0, true);
  }

  text(headingFont(), 22, 400, tr(STR_STORE_BLURB), width - 44);
  renderer.drawLine(20, 436, width - 20, 436);
  if (book.summary.empty()) {
    blurbPages = 1;
    paragraph(UI_12_FONT_ID, 22, 452, tr(STR_STORE_NO_BLURB), width - 44, 2);
    return;
  }
  const int lineHeight = renderer.getLineHeight(NOTOSERIF_14_FONT_ID);
  const int perPage = std::max(1, (750 - 450) / lineHeight);
  const auto lines = renderer.wrappedText(NOTOSERIF_14_FONT_ID, book.summary.c_str(), width - 44, 200);
  blurbPages = std::max(1, (static_cast<int>(lines.size()) + perPage - 1) / perPage);
  blurbPage = std::min(blurbPage, blurbPages - 1);
  int lineY = 448;
  for (int i = blurbPage * perPage; i < static_cast<int>(lines.size()) && i < (blurbPage + 1) * perPage; ++i) {
    renderer.drawText(NOTOSERIF_14_FONT_ID, 22, lineY, lines[i].c_str(), true);
    lineY += lineHeight;
  }
  if (blurbPages > 1) {
    centered(UI_12_FONT_ID, {0, 756, width, 40}, std::to_string(blurbPage + 1) + " / " + std::to_string(blurbPages));
    if (blurbPage > 0) button({20, 756, 110, 40}, "‹", Action::PREV);
    if (blurbPage + 1 < blurbPages) button({width - 130, 756, 110, 40}, "›", Action::NEXT);
  }
}

void BookStoreActivity::render(RenderLock&&) {
  renderer.clearScreen();
  hits.clear();
  const int width = renderer.getScreenWidth();
  switch (view) {
    case View::HOME:
      renderHome();
      break;
    case View::BROWSE:
      renderBrowse();
      break;
    case View::MENU:
    case View::PICK:
      renderList();
      break;
    case View::BOOK:
      renderBook();
      break;
    case View::DOWNLOAD: {
      header("", false);
      centered(UI_12_FONT_ID, {0, 300, width, 40}, tr(STR_DOWNLOADING));
      centered(UI_12_FONT_ID, {0, 340, width, 40}, book.title);
      renderer.drawRect(60, 400, width - 120, 18);
      if (downloadTotal > 0) {
        renderer.fillRect(62, 402, static_cast<int>((width - 124) * static_cast<uint64_t>(downloaded) / downloadTotal),
                          14);
      }
      break;
    }
    case View::MESSAGE:
      header(tr(STR_OPDS_BROWSER), false);
      centered(UI_12_FONT_ID, {0, 300, width, 40}, message);
      button({60, 380, width - 120, 58}, tr(STR_TAP_TO_RETRY), Action::RETRY);
      button({60, 460, width - 120, 58}, tr(STR_STORE_CATALOGS), Action::CATALOGS);
      break;
  }
  if (busy) {
    renderer.fillRect(140, 372, width - 280, 56, false);
    renderer.drawRect(140, 372, width - 280, 56);
    centered(UI_12_FONT_ID, {140, 372, width - 280, 56}, tr(STR_LOADING));
  }
  renderer.displayBuffer();
}
