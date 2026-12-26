#include "Shelf.h"

#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <strings.h>

#include <cstdio>
#include <cstdlib>
#include <string>

#include "../activities/ActivityManager.h"
#include "../activities/settings/RssFeedListActivity.h"
#include "ShelfFolderActivity.h"
#include "ShelfState.h"
#include "activities/browser/OpdsBookBrowserActivity.h"
#include "battleship/BattleshipActivity.h"
#include "cardparty/CardPartyActivity.h"
#include "checkers/CheckersActivity.h"
#include "chess/ChessActivity.h"
#include "components/icons/uiIcons.h"
#include "connectfour/ConnectFourActivity.h"
#include "connections/ConnectionsActivity.h"
#include "dungeon/DungeonActivity.h"
#include "forehead/ForeheadActivity.h"
#include "hackernews/HackerNewsActivity.h"
#include "insider/InsiderActivity.h"
#include "instapaper/InstapaperActivity.h"
#include "jaipur/JaipurActivity.h"
#include "wifi-scanner/WifiScannerActivity.h"
// WiFi scan/softAP and display-only apps: run in the simulator with fake data.
#include "ap-cloner/ApClonerActivity.h"
#include "ap-history-logger/ApHistoryLoggerActivity.h"
#include "barcode/BarcodeActivity.h"
#include "beacon-test/BeaconTestActivity.h"
#include "bulletin-board/BulletinBoardActivity.h"
#include "captive-portal/CaptivePortalActivity.h"
#include "credential-viewer/CredentialViewerActivity.h"
#include "dead-drop/DeadDropActivity.h"
#include "key-copier/KeyCopierActivity.h"
#include "network-change/NetworkChangeActivity.h"
#include "perimeter-watch/PerimeterWatchActivity.h"
#include "signal-triangulation/SignalTriangulationActivity.h"
#include "ssid-channel/SsidChannelActivity.h"
#include "usb-hid/UsbHidActivity.h"
#include "vehicle-finder/VehicleFinderActivity.h"
#include "vendor-oui/VendorOuiActivity.h"
#include "wardriving/WardrivingActivity.h"
#include "wifi-creds/WifiCredsActivity.h"
#include "wifi-heatmap/WifiHeatMapActivity.h"
// Real network app bodies share virtual WiFi and deterministic fixtures.
#include "airtag-test/AirTagTestActivity.h"
#include "ble-beacon/BleBeaconActivity.h"
#include "ble-contact/BleContactExchangeActivity.h"
#include "ble-keyboard/BleKeyboardActivity.h"
#include "ble-proximity/BleProximityActivity.h"
#include "ble-scanner/BleScannerActivity.h"
#include "ble-spam/BleSpamActivity.h"
#include "calculator/CalculatorActivity.h"
#include "cipher/CipherActivity.h"
#include "clock/ClockActivity.h"
#include "countdown/CountdownActivity.h"
#include "crowd-density/CrowdDensityActivity.h"
#include "deauth-detector/DeauthDetectorActivity.h"
#include "device-fingerprinter/DeviceFingerprinterActivity.h"
#include "device-info/DeviceInfoActivity.h"
#include "dns-lookup/DnsLookupActivity.h"
#include "fire/FireActivity.h"
#include "host-scanner/HostScannerActivity.h"
#include "http-client/HttpClientActivity.h"
#include "knucklebones/KnucklebonesActivity.h"
#include "mdns-browser/MdnsBrowserActivity.h"
#include "mesh-chat/MeshChatActivity.h"
#include "minesweeper/MinesweeperActivity.h"
#include "morse-code/MorseCodeActivity.h"
#include "murdle/MurdleActivity.h"
#include "network-monitor/NetworkMonitorActivity.h"
#include "ntfy/NtfyActivity.h"
#include "otp-generator/OtpGeneratorActivity.h"
#include "packet-monitor/PacketMonitorActivity.h"
#include "password-manager/PasswordManagerActivity.h"
#include "ping/PingActivity.h"
#include "player/PlayerActivity.h"
#include "probe-sniffer/ProbeSnifferActivity.h"
#include "qr-generator/QrGeneratorActivity.h"
#include "qr-totp/QrTotpActivity.h"
#include "quick-wipe/QuickWipeActivity.h"
#include "randwelt/RandweltActivity.h"
#include "screen-decoy/ScreenDecoyActivity.h"
#include "sd-encryption/SdEncryptionActivity.h"
#include "sd-file-browser/SdFileBrowserActivity.h"
#include "seasalt/SeaSaltActivity.h"
#include "security-pin/SecurityPinActivity.h"
#include "shakes/ShakesActivity.h"
#include "solitaire/SolitaireActivity.h"
#include "status/StatusActivity.h"
#include "steganography/SteganographyActivity.h"
#include "study/StudyActivity.h"
#include "sudoku/SudokuActivity.h"
#include "tarot/TarotActivity.h"
#include "totp/TotpActivity.h"
#include "toybattle/ToyBattleActivity.h"
#include "tracker-detector/TrackerDetectorActivity.h"
#include "trivia/TriviaActivity.h"
#include "ui/ToyboxIcons.h"
#include "unit-converter/UnitConverterActivity.h"
#include "usb-mass-storage/UsbMassStorageActivity.h"
#include "wavelength/WavelengthActivity.h"
#include "wifi-connect/WifiConnectActivity.h"
#include "wifi-diagnostics/WifiDiagnosticsActivity.h"
#include "wifi-scanner/WifiScannerActivity.h"
#include "wifi-test/WifiTestActivity.h"
#include "xkcd/XkcdActivity.h"
#include "yahtzee/YahtzeeActivity.h"

namespace {

// Icons come from tools_local/toybox/icons.txt via Lucide. Picked for silhouette
// rather than literalness: a crown, a hull, a grid and a card suit share no
// shape, so a row is scannable before the label is read.
constexpr shelf::Item kGames[] = {
    {"CHESS", &icon_chess_32, &ChessActivity::create, 1},
    {"BATTLESHIP", &icon_battleship_32, &BattleshipActivity::create, 1},
    {"CARDS WHATEVER", &icon_trivia_32, &CardPartyActivity::create, 2},
    {"CONNECTIONS", &icon_connections_32, &ConnectionsActivity::create, 0},
    {"SOLITAIRE", &icon_solitaire_32, &SolitaireActivity::create, 0},
    {"D&DIAGRAMS", &icon_dungeon_32, &DungeonActivity::create, 0},
    {"INSIDER", &icon_insider_32, &InsiderActivity::create, 2},
    {"JAIPUR", &icon_jaipur_32, &JaipurActivity::create, 1},
    {"SEA SALT", &icon_seasalt_32, &SeaSaltActivity::create, 1},
    {"MURDLE", &icon_murdle_32, &MurdleActivity::create, 0},
    {"CHECKERS", &icon_checkers_32, &CheckersActivity::create, 1},
    {"CONNECT FOUR", &icon_connectfour_32, &ConnectFourActivity::create, 1},
    {"YAHTZEE", &icon_yahtzee_32, &YahtzeeActivity::create, 1},
    {"KNUCKLEBONES", &icon_knucklebones_32, &KnucklebonesActivity::create, 1},
    {"MINESWEEPER", &icon_minesweeper_32, &MinesweeperActivity::create, 0},
    {"SUDOKU", &icon_sudoku_32, &SudokuActivity::create, 0},
    {"TAROT", &icon_games_32, &TarotActivity::create, 0},
    {"RANDWELT", &icon_dungeon_32, &RandweltActivity::create, 0},
    {"TOY BATTLE", &icon_toybattle_32, &ToyBattleActivity::create, 1},
    {"FOREHEAD", &icon_forehead_32, &ForeheadActivity::create, 2},
    {"TRIVIA", &icon_trivia_32, &TriviaActivity::create, 0},
    {"WAVELENGTH", &icon_wavelength_32, &WavelengthActivity::create, 2},
    {"S&F", &icon_shakes_32, &ShakesActivity::create, 0},
};
constexpr shelf::Item kApps[] = {
    {"PLAYER", &icon_user_28, &PlayerActivity::create, 1},
    {"STUDY", &icon_study_32, &StudyActivity::create, 0},
    {"HACKER NEWS", &icon_hackernews_32, &HackerNewsActivity::create, 0},
    {"XKCD", &icon_xkcd_32, &XkcdActivity::create, 0},
    {"RSS READER", &icon_hackernews_32, &RssFeedListActivity::create, 0},
    {"STATUS", &icon_network_28, &StatusActivity::create, 6},
    {"NTFY", &icon_bell_32, &NtfyActivity::create, 0},
    {"AUTHENTICATOR", &icon_lock_28, &TotpActivity::create, 2},
    {"GET BOOKS", &icon_getbooks_32, &OpdsBookBrowserActivity::create, 0},
    {"INSTAPAPER", &icon_instapaper_32, &InstapaperActivity::create, 0},
    {"WIFI SCANNER", &icon_wifi_28, &WifiScannerActivity::create, 3},
    // WiFi scan-only apps: no promiscuous mode, simulator WiFi returns fake APs.
    {"NET CHANGE", &icon_wifi_28, &NetworkChangeActivity::create, 3},
    {"AP HISTORY", &icon_wifi_28, &ApHistoryLoggerActivity::create, 3},
    {"WARDRIVING", &icon_wifi_28, &WardrivingActivity::create, 3},
    {"WIFI HEATMAP", &icon_wifi_28, &WifiHeatMapActivity::create, 3},
    {"TRIANGULATION", &icon_wifi_28, &SignalTriangulationActivity::create, 3},
    {"VENDOR OUI", &icon_wifi_28, &VendorOuiActivity::create, 3},
    {"PERIMETER WATCH", &icon_wifi_28, &PerimeterWatchActivity::create, 3},
    {"VEHICLE FINDER", &icon_wifi_28, &VehicleFinderActivity::create, 3},
    // SoftAP apps: create a fake AP, no real radio needed.
    {"BEACON FLOOD", &icon_radio_28, &BeaconTestActivity::create, 4},
    {"AP CLONER", &icon_radio_28, &ApClonerActivity::create, 4},
    {"CAPTIVE PORTAL", &icon_radio_28, &CaptivePortalActivity::create, 4},
    {"SSID CHANNEL", &icon_wifi_28, &SsidChannelActivity::create, 3},
    {"DEAD DROP", &icon_network_28, &DeadDropActivity::create, 6},
    {"BULLETIN BOARD", &icon_network_28, &BulletinBoardActivity::create, 6},
    // Display/storage-only apps: no hardware radios used.
    {"WIFI CREDS QR", &icon_wifi_28, &WifiCredsActivity::create, 3},
    {"CRED VIEWER", &icon_lock_28, &CredentialViewerActivity::create, 2},
    {"BARCODE GEN", &icon_wrench_28, &BarcodeActivity::create, 1},
    {"KEY COPIER", &icon_wrench_28, &KeyCopierActivity::create, 1},
    {"USB HID", &icon_wrench_28, &UsbHidActivity::create, 1},
    {"BLE PROXIMITY", &icon_bluetooth_28, &BleProximityActivity::create, 5},
    {"BLE SCANNER", &icon_bluetooth_28, &BleScannerActivity::create, 5},
    {"BLE CONTACT", &icon_bluetooth_28, &BleContactExchangeActivity::create, 5},
    {"TRACKER DETECT", &icon_bluetooth_28, &TrackerDetectorActivity::create, 5},
    {"PROBE SNIFFER", &icon_wifi_28, &ProbeSnifferActivity::create, 3},
    {"CROWD DENSITY", &icon_wifi_28, &CrowdDensityActivity::create, 3},
    {"DEV FINGERPRINT", &icon_wifi_28, &DeviceFingerprinterActivity::create, 3},
    {"DEAUTH DETECTOR", &icon_wifi_28, &DeauthDetectorActivity::create, 3},
    {"PACKET MONITOR", &icon_wifi_28, &PacketMonitorActivity::create, 3},
    {"NETWORK MONITOR", &icon_wifi_28, &NetworkMonitorActivity::create, 3},
    {"BLE BEACON", &icon_radio_28, &BleBeaconActivity::create, 4},
    {"AIRTAG SPOOF", &icon_radio_28, &AirTagTestActivity::create, 4},
    {"WIFI DEAUTH", &icon_radio_28, &WifiTestActivity::create, 4},
    {"BLE SPAM", &icon_radio_28, &BleSpamActivity::create, 4},
    {"BLE KEYBOARD", &icon_bluetooth_28, &BleKeyboardActivity::create, 5},
    {"MESH CHAT", &icon_network_28, &MeshChatActivity::create, 6},
    {"FIRE", &icon_radio_28, &FireActivity::create, 4},
    {"HOST SCANNER", &icon_network_28, &HostScannerActivity::create, 6},
    {"HTTP CLIENT", &icon_network_28, &HttpClientActivity::create, 6},
    {"MDNS BROWSER", &icon_network_28, &MdnsBrowserActivity::create, 6},
    {"DNS LOOKUP", &icon_network_28, &DnsLookupActivity::create, 6},
    {"WIFI CONNECT", &icon_wifi_28, &WifiConnectActivity::create, 3},
    {"PING", &icon_network_28, &PingActivity::create, 6},
    {"CALCULATOR", &icon_wrench_28, &CalculatorActivity::create, 1},
    {"CIPHER TOOLS", &icon_lock_28, &CipherActivity::create, 2},
    {"CLOCK", &icon_wrench_28, &ClockActivity::create, 1},
    {"COUNTDOWN", &icon_wrench_28, &CountdownActivity::create, 1},
    {"DEVICE INFO", &icon_wrench_28, &DeviceInfoActivity::create, 1},
    {"WIFI DIAG", &icon_wifi_28, &WifiDiagnosticsActivity::create, 3},
    {"MORSE CODE", &icon_wrench_28, &MorseCodeActivity::create, 1},
    {"OTP GENERATOR", &icon_lock_28, &OtpGeneratorActivity::create, 2},
    {"PASSWORD MANAGER", &icon_lock_28, &PasswordManagerActivity::create, 2},
    {"QR GENERATOR", &icon_wrench_28, &QrGeneratorActivity::create, 1},
    {"SD FILE BROWSER", &icon_wrench_28, &SdFileBrowserActivity::create, 1},
    {"UNIT CONVERTER", &icon_wrench_28, &UnitConverterActivity::create, 1},
    {"STEGANOGRAPHY", &icon_lock_28, &SteganographyActivity::create, 2},
    {"SD ENCRYPTION", &icon_lock_28, &SdEncryptionActivity::create, 2},
    {"SECURITY PIN", &icon_lock_28, &SecurityPinActivity::create, 2},
    {"QUICK WIPE", &icon_lock_28, &QuickWipeActivity::create, 2},
    {"SCREEN DECOY", &icon_lock_28, &ScreenDecoyActivity::create, 2},
    {"QR TOTP", &icon_lock_28, &QrTotpActivity::create, 2},
    {"USB STORAGE", &icon_wrench_28, &UsbMassStorageActivity::create, 1},
};

// Kategorien je Ordner; Item::category ist der Index hierein.
constexpr shelf::Category kGameCategories[] = {
    {StrId::STR_CAT_SOLO, &icon_user_28},
    {StrId::STR_CAT_TWO, &icon_users_28},
    {StrId::STR_CAT_GROUP, &icon_party_28},
};
constexpr shelf::Category kAppCategories[] = {
    {StrId::STR_CAT_LEARN, &icon_newspaper_28}, {StrId::STR_CAT_TOOLS, &icon_wrench_28},
    {StrId::STR_CAT_SECURITY, &icon_lock_28},   {StrId::STR_CAT_WIFI, &icon_wifi_28},
    {StrId::STR_CAT_RADIO, &icon_radio_28},     {StrId::STR_CAT_BLUETOOTH, &icon_bluetooth_28},
    {StrId::STR_CAT_NETWORK, &icon_network_28},
};

// The two rows Home grows, in reading order. Titles are Title Case because
// these sit in upstream's Home list and have to look like it; the folder screen
// shouts its own header, which is our side of the line. A third folder is one row here and
// nothing else: the Home hook counts this table rather than knowing its length.
constexpr shelf::Folder kFolders[] = {
    {"Games", UIIcon::Games, &icon_games_32, kGames, static_cast<int>(sizeof(kGames) / sizeof(shelf::Item)), true,
     kGameCategories, static_cast<int>(std::size(kGameCategories))},
    {"Apps", UIIcon::Apps, &icon_apps_32, kApps, static_cast<int>(sizeof(kApps) / sizeof(shelf::Item)), false,
     kAppCategories, static_cast<int>(std::size(kAppCategories))},
};

constexpr int kFolderCount = static_cast<int>(sizeof(kFolders) / sizeof(kFolders[0]));

// An item with no icon draws a blank gutter and nothing says so. Caught at
// compile time rather than in a test, because a test can be forgotten and this
// cannot: a new row without an icon does not build.
constexpr bool everyItemHasAnIcon() {
  for (const auto& folder : kFolders) {
    for (int i = 0; i < folder.count; ++i) {
      if (folder.items[i].icon == nullptr) return false;
    }
  }
  return true;
}
static_assert(everyItemHasAnIcon(), "every shelf item needs an icon; see tools_local/toybox/icons.txt");

constexpr bool everyFolderHasAMark() {
  for (const auto& folder : kFolders) {
    if (folder.mark == nullptr) return false;
  }
  return true;
}
static_assert(everyFolderHasAMark(), "every shelf folder needs a mark; see tools_local/toybox/icons.txt");

// Beside the reader's own state and the player's name, so clearing
// `.crosspoint/` clears this too and there is one place to look. Inside the
// guard because the host build has no storage and an unused constant is a
// -Werror failure there.
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
constexpr char kStatePath[] = "/.crosspoint/shelf.cfg";
#endif

// Where leave() sends an app. Set when an item is opened, read when it leaves.
// -1 means "nothing is open below Home", which is what a folder itself sees.
int openFolderIndex = -1;

// The remembered position, mirroring /.crosspoint/shelf.cfg:
//
// - `lastFolder`: which shelf row Home should land on when you come back out.
//   CrossPoint restores Home's selection by matching the departing activity's
//   name against its own HomeMenuItem list, which cannot know about ours, so
//   without this you leave GAMES and the cursor is sitting on Browse Files.
// - `resumeRow`: per folder, the row it reopens on. The row of the item last
//   opened from it, or -- when you paged and then walked out without opening
//   anything -- the first row of the page you were looking at. It is the page
//   you were ON, not the page holding the game you last played; those are the
//   same thing until you browse and leave, and browsing and leaving is the case
//   that was wrong.
// - `openTitle`: the item that was open when the device went to sleep, which is
//   what wake reopens instead of dropping you on Home.
//
// All of it survives the device going to sleep, which none of it did before.
// `main.cpp` deep-sleeps on the idle timeout and says of it that wake is
// effectively a chip reset, so every time Mario put the device down and came
// back the shelf had forgotten which game he was playing.
//
// Written next to the reader's own state rather than into CrossPointState,
// which is upstream's file: a fork-local fact belongs in a fork-local file, and
// player.cfg already established the pattern.
shelf::State state;
bool stateLoaded = false;

// The Activity that the open item launched, by name. `openFolderIndex` alone
// cannot answer "is that item still what is on screen": the Home gesture leaves
// an app without going through leave(), so a sleep from Home would otherwise
// record the game you left ten minutes ago as still open. A pushed sub-screen
// (the frontlight panel) also fails this check, and falls back to Home the way
// every wake used to.
std::string openActivityName;

// Zuletzt geöffnete Einträge, neueste zuerst, ein Titel je Zeile.
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
constexpr char kRecentPath[] = "/.crosspoint/shelf-recent.cfg";
#endif
constexpr int kRecentMax = 6;
char recentTitles[kRecentMax][shelf::MAX_ITEM_TITLE + 1] = {};
bool recentLoaded = false;

void loadRecent() {
  if (recentLoaded) return;
  recentLoaded = true;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  if (!Storage.exists(kRecentPath)) return;
  char buffer[kRecentMax * (shelf::MAX_ITEM_TITLE + 1) + 1] = {};
  if (Storage.readFileToBuffer(kRecentPath, buffer, sizeof(buffer)) == 0) return;
  const char* line = buffer;
  for (int i = 0; i < kRecentMax && *line != '\0';) {
    const size_t length = strcspn(line, "\n");
    if (length > 0 && length <= shelf::MAX_ITEM_TITLE) {
      memcpy(recentTitles[i], line, length);
      recentTitles[i][length] = '\0';
      ++i;
    }
    line += length;
    if (*line == '\n') ++line;
  }
#endif
}

void rememberRecent(const char* title) {
  loadRecent();
  if (strcmp(recentTitles[0], title) == 0) return;
  int from = 1;
  while (from < kRecentMax - 1 && strcmp(recentTitles[from], title) != 0) ++from;
  for (int i = from; i > 0; --i) memcpy(recentTitles[i], recentTitles[i - 1], sizeof(recentTitles[i]));
  snprintf(recentTitles[0], sizeof(recentTitles[0]), "%s", title);
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  String out;
  for (const auto& entry : recentTitles) {
    if (entry[0] == '\0') break;
    out += entry;
    out += '\n';
  }
  Storage.writeFile(kRecentPath, out);
#endif
}

// A title that does not fit the state file cannot be resumed, and would fail
// silently at the write. Caught at compile time instead, next to the icon and
// mark checks, so a long-titled new game does not build.
constexpr bool everyTitleFitsTheStateFile() {
  for (const auto& folder : kFolders) {
    for (int i = 0; i < folder.count; ++i) {
      if (shelf::constexprLength(folder.items[i].title) > shelf::MAX_ITEM_TITLE) return false;
    }
  }
  return true;
}
static_assert(everyTitleFitsTheStateFile(), "shelf item titles must fit shelf::MAX_ITEM_TITLE; see ShelfState.h");
static_assert(kFolderCount <= shelf::MAX_FOLDERS, "raise shelf::MAX_FOLDERS in ShelfState.h");

// Row limits as the registry stands now, for parseState's clamp.
const int* itemLimits() {
  static int limits[shelf::MAX_FOLDERS] = {};
  for (int i = 0; i < kFolderCount; ++i) limits[i] = kFolders[i].count - 1;
  return limits;
}

// The folder and row of the item with this title, case-insensitively. The one
// place a title is turned back into a row, shared by wake and by the
// autostart environment variable.
bool findItemByTitle(const char* title, int& folder, int& item) {
  for (int f = 0; f < kFolderCount; ++f) {
    for (int i = 0; i < kFolders[f].count; ++i) {
      if (strcasecmp(kFolders[f].items[i].title, title) == 0) {
        folder = f;
        item = i;
        return true;
      }
    }
  }
  return false;
}

// The parse and the format live in ShelfState.cpp, where a host test can reach
// them without a card: the file has to survive a truncated write, a file
// written before wake could resume, and a game renamed since it was written.
void loadState() {
  stateLoaded = true;
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  if (!Storage.exists(kStatePath)) return;
  char buffer[96] = {};
  if (Storage.readFileToBuffer(kStatePath, buffer, sizeof(buffer)) == 0) return;
  // Fails quietly: the worst a corrupt file can cost is starting at the top,
  // and there is nothing for anyone to do about it.
  shelf::parseState(buffer, kFolderCount, itemLimits(), state);
#endif
}

void saveState() {
#if defined(ARDUINO_ARCH_ESP32) || defined(SIMULATOR)
  char line[96];
  const size_t used = shelf::formatState(state, kFolderCount, line, sizeof(line));
  if (used == 0) {
    LOG_ERR("SHELF", "State line did not fit %d bytes", static_cast<int>(sizeof(line)));
    return;
  }
  Storage.writeFile(kStatePath, String(line));
#endif
}

// Every path that reads or writes the remembered position goes through this
// first. Lazily rather than at boot because the shelf has no init hook, and
// unconditionally rather than only on the read paths because openFolder passes
// the current resumeRow back in: without the load, the first navigation of a
// session would write the defaults over the saved file and the persistence
// would silently do nothing.
void ensureLoaded() {
  if (!stateLoaded) loadState();
}

// Only when something actually changed. Opening a folder happens on every Back,
// and SPIFFS sectors have a finite erase count, so an unconditional write here
// would be a write per navigation for no gain.
void saveIfChanged(const int folder, const int row) {
  ensureLoaded();
  if (state.lastFolder == folder && (folder < 0 || state.resumeRow[folder] == row)) return;
  state.lastFolder = folder;
  if (folder >= 0) state.resumeRow[folder] = row;
  saveState();
}

// The item wake should reopen, or none. Kept separate from saveIfChanged
// because the two facts change on different events: the position changes as you
// navigate, this changes when an item opens, closes, or is left behind.
void setOpenTitle(const char* title) {
  ensureLoaded();
  const char* wanted = title == nullptr ? "" : title;
  if (strcmp(state.openTitle, wanted) == 0) return;
  snprintf(state.openTitle, sizeof(state.openTitle), "%s", wanted);
  saveState();
}

// Replaces the running activity, or logs and stays put. Every launch in this
// file funnels through here so an OOM cannot leave the shelf thinking it opened
// something it did not.
bool replaceWith(std::unique_ptr<Activity> activity, const char* what) {
  if (!activity) {
    LOG_ERR("SHELF", "OOM opening %s", what);
    return false;
  }
  activityManager.replaceActivity(std::move(activity));
  // Read back from the activity itself rather than written down beside the
  // registry: a table mapping titles to activity names would be a second copy
  // of a fact the activity already carries, and would rot the first time one is
  // renamed. Asked after the request, because Activity::name is not ours to
  // read directly.
  openActivityName = activityManager.currentActivityName();
  return true;
}

}  // namespace

namespace shelf {

const Folder* folders() { return kFolders; }

int folderCount() { return kFolderCount; }

const char* folderTitle(const int index) {
  if (index == 0) return tr(STR_GAMES);
  if (index == 1) return tr(STR_APPS);
  return index >= 0 && index < kFolderCount ? kFolders[index].title : "";
}

void openFolder(const int index, GfxRenderer& renderer, MappedInputManager& mappedInput, const int category) {
  if (index < 0 || index >= kFolderCount) {
    LOG_ERR("SHELF", "Bad folder index: %d", index);
    return;
  }
  // Opening a folder means nothing below it is open any more. Clearing here
  // rather than in leave() keeps the fact true even when a folder is reached by
  // some route that did not go through leave().
  openFolderIndex = -1;
  ensureLoaded();
  saveIfChanged(index, state.resumeRow[index]);
  setOpenTitle(nullptr);
  replaceWith(ShelfFolderActivity::create(renderer, mappedInput, index, category), kFolders[index].title);
}

bool openItem(const int folder, const int item, GfxRenderer& renderer, MappedInputManager& mappedInput) {
  if (folder < 0 || folder >= kFolderCount) {
    LOG_ERR("SHELF", "Bad folder index: %d", folder);
    return false;
  }
  const Folder& parent = kFolders[folder];
  if (item < 0 || item >= parent.count) {
    LOG_ERR("SHELF", "Bad item index %d in %s", item, parent.title);
    return false;
  }

  // Recorded before the launch, not after: replaceActivity destroys the caller,
  // so there is no "after" to run in.
  openFolderIndex = folder;
  saveIfChanged(folder, item);
  setOpenTitle(parent.items[item].title);
  rememberRecent(parent.items[item].title);
  if (!replaceWith(parent.items[item].create(renderer, mappedInput), parent.items[item].title)) {
    openFolderIndex = -1;
    setOpenTitle(nullptr);
    return false;
  }
  return true;
}

void autostartFromEnv(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  // Once per process: leaving the app afterwards must land on the shelf like
  // any other exit, not bounce straight back in.
  static bool consumed = false;
  if (consumed) {
    return;
  }
  const char* wanted = std::getenv("CROSSPLAY_AUTOSTART");
  if (wanted == nullptr || *wanted == '\0') {
    return;
  }
  consumed = true;
  int folder = -1;
  int item = -1;
  if (!findItemByTitle(wanted, folder, item)) {
    LOG_ERR("SHELF", "Autostart: no item titled '%s'", wanted);
    return;
  }
  LOG_INF("SHELF", "Autostart into %s", kFolders[folder].items[item].title);
  openItem(folder, item, renderer, mappedInput);
}

void rememberForWake(const char* currentActivityName) {
  ensureLoaded();
  if (state.openTitle[0] == '\0') return;
  // An item is only still open if the activity it launched is the one on
  // screen. Leaving a game by the Home gesture never passes through leave(),
  // so without this a sleep taken on Home would resume into the game you left.
  const char* onScreen = currentActivityName == nullptr ? "" : currentActivityName;
  if (openActivityName.empty() || openActivityName != onScreen) {
    LOG_DBG("SHELF", "Sleeping on %s, not %s: nothing to resume", onScreen, state.openTitle);
    setOpenTitle(nullptr);
  }
}

bool resumeFromWake(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  ensureLoaded();
  if (state.openTitle[0] == '\0') return false;

  int folder = -1;
  int item = -1;
  if (!findItemByTitle(state.openTitle, folder, item)) {
    // The card outlives firmware updates, so the item may have been renamed or
    // removed since it was written. Home, and forget it.
    LOG_INF("SHELF", "Wake: nothing titled '%s' any more", state.openTitle);
    setOpenTitle(nullptr);
    return false;
  }

  LOG_INF("SHELF", "Wake: resuming %s", kFolders[folder].items[item].title);
  return openItem(folder, item, renderer, mappedInput);
}

void openPlayer(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  // Only the folder footer offers it, and only a folder that shows the name, so
  // lastFolder is the folder we are standing in. Recorded before the launch for
  // the same reason openItem does it: replaceActivity destroys the caller.
  ensureLoaded();
  openFolderIndex = state.lastFolder;
  setOpenTitle(nullptr);
  if (!replaceWith(PlayerActivity::create(renderer, mappedInput), "Player")) {
    openFolderIndex = -1;
  }
}

int recentItems(const int folder, int* out, const int max) {
  if (folder < 0 || folder >= kFolderCount) return 0;
  loadRecent();
  int found = 0;
  for (int r = 0; r < kRecentMax && found < max; ++r) {
    for (int i = 0; i < kFolders[folder].count; ++i) {
      if (strcmp(recentTitles[r], kFolders[folder].items[i].title) == 0) {
        out[found++] = i;
        break;
      }
    }
  }
  return found;
}

void leave(GfxRenderer& renderer, MappedInputManager& mappedInput) {
  if (openFolderIndex >= 0) {
    // Aus einer App zurück: in die Kategorie, aus der sie kam. PLAYER hat
    // keinen Eintrag und führt auf die Übersicht.
    ensureLoaded();
    const Folder& parent = kFolders[openFolderIndex];
    const int row = state.resumeRow[openFolderIndex];
    const bool fromItem = state.openTitle[0] != '\0' && row >= 0 && row < parent.count;
    openFolder(openFolderIndex, renderer, mappedInput, fromItem ? parent.items[row].category : -1);
    return;
  }
  activityManager.goHome();
}

int resumeRowIn(const int index) {
  ensureLoaded();
  return index >= 0 && index < kFolderCount ? state.resumeRow[index] : 0;
}

void rememberRowIn(const int index, const int row) {
  if (index < 0 || index >= kFolderCount) {
    LOG_ERR("SHELF", "Bad folder index: %d", index);
    return;
  }
  if (row < 0 || row >= kFolders[index].count) {
    LOG_ERR("SHELF", "Bad row %d in %s", row, kFolders[index].title);
    return;
  }
  saveIfChanged(index, row);
}

const freeink::Icon* folderMark(const int index) {
  return index >= 0 && index < kFolderCount ? kFolders[index].mark : nullptr;
}

}  // namespace shelf
