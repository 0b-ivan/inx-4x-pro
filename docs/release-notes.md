CrossPlay release for **Xteink X4 Pro**.

### What is new in 1.16.15

**Sicherheit**

- Jede HTTPS-Verbindung prüft jetzt Zertifikat und Hostnamen: Updates,
  Downloads, OPDS und KOReader-Sync. Vorher ließ sich im selben WLAN eine
  fremde Firmware unterschieben.
- Server mit eigener CA oder selbst signiertem Zertifikat brauchen das
  Wurzelzertifikat als `/.crosspoint/tls-roots.pem` auf der SD-Karte.
- Server mit Zertifikaten von Go Daddy oder Starfield (Wurzel „G2“) gehen
  derzeit nicht.

**Stabilität**

- Der Task, der jeden Bildschirm zeichnet, hat jetzt 16 KB Stack statt 8 KB.
  Das war eine mögliche Ursache für zufällige Neustarts.

**Fremde Server**

- Study-Sync mit Anki ist vorerst abgeschaltet. Lernen mit den Decks auf der
  Karte geht weiter, neue Decks kommen über die Study-Seite der Projektseite.
- Der mitgelieferte Katalog „Get Books“ auf fremder Infrastruktur entfällt.
  Project Gutenberg bleibt.
- Das xkcd-Pack kommt aus den Releases dieses Repos.

### What is new in 1.16.14

**New: Connect Four in the phone browser**

Connect Four gets PLAY BROWSER: the X4 opens a short-range game
hotspot and shows a Wi-Fi QR code and a game QR code. The phone
plays in its browser against the X4 on a 7x6 board; the X4 always
moves first and stays the referee. X4 discs are ivory with an X,
browser discs dark and hatched with a B. A reloaded phone gets its
seat back; a second phone cannot take it over. PLAY and PLAY
NEARBY are unchanged.

**Battleship in the browser, hardened**

The phone's seat is bound to a private 128-bit key, so another
browser on the hotspot can no longer read or change the X4's
player accounts or names. A lost reply no longer blocks the
reconnect, the browser's random fleet uses the X4's hardware
random source, and the browser grid now uses the X4's
coordinates (letters for columns, numbers for rows).

**Open game hotspots**

The Battleship and Connect Four game hotspots have no Wi-Fi
password: the QR code joins directly. Traffic on these hotspots is
not encrypted; only play with people nearby you trust.

### What is new in 1.16.13

**New game: Cards Against Whatever**

A party card game for 3 to 8 players. The X4 Pro is the game
master; every player joins with a phone browser by scanning the
QR code, over the X4's own hotspot or an existing Wi-Fi. No app
install. Rotating Juror, Pick 1/2/3, private hands, anonymous
answers until the reveal, German and English UI on X4 and phones.

The X4 runs the table: rounds, answer and Juror clocks with a
one-time extension and +TIME, pause, waiting for a dropped
player, remove a player, end for everyone, rematch. Every player
may swap one hand card per round. Rounds are rounded to a
multiple of the table so everyone judges equally often.

**Card packs**

The built-in deck is a short German demo. Card packs are SD files
in /games/cardparty/packs/ or a download from the cardparty-packs
release in [03] DECK; up to eight packs play together.
Categories switch in [04] CATEGORIES; adult categories always
start off. No pack text rides inside the OTA firmware image.

**Wall of Fame**

Phones keep a player identity, shown as Name and a word. Games,
wins, rounds and the latest winning sentences are kept on SD with
a crash-safe backup.

### What is new in 1.16.12

**German Trivia questions via Wi-Fi and separate SD data pack**

The German-language Trivia menu offers GET GERMAN QUESTIONS when
it currently falls back to English. Download installs the
data-only trivia-de-pack prerelease to /trivia/pack-de.dat.
The existing /trivia/pack.dat English questions and progress
remain untouched. The XTRIVIA language flag is validated before
replacing the destination.

This data pack currently contains 3,344 German questions, with
machine-translated early-access entries needing editorial review.
No question data rides inside the OTA firmware image.

**Current main changes included**

Built on all latest main commits, including centralized German
UI localization, ESP32 reset-reason diagnostics and corrected
CI and release automation.

### What is new in 1.16.11

**German UI localization and review safeguards**

German UI labels and contextual strings now share an audited
translation catalogue. Host tests check catalogue consistency
and screen-label widths on the 480px X4 Pro display.
Trivia translation pilots generate review-only drafts; they
do not ship an unreviewed German question pack.

**Reset-reason diagnostics**

The X4 Pro reports the ESP-IDF reset reason in its BOOT log,
helping investigate unexpected device restarts and MeshChat
crashes. This is diagnostic instrumentation, not a crash fix.
The native SDL simulator excludes this hardware-only API.

**CI and Nightly release maintenance**

Nightly prereleases can be explicitly dispatched against
tested main commits without depending on a stale feature
branch. Firmware, simulator and host checks remain mandatory.

### What is new in 1.16.10

**New: WIFI DIAG (read-only WLAN diagnostics)**

A dedicated Xteink X4 Pro hardware diagnostics screen displays
chip and ESP-IDF version, WiFi radio mode, connection status,
IP address, RSSI, channel, power-save mode and ESP-IDF API
errors with names and hexadecimal codes.

The screen supports touch navigation, scrolling and Refresh.
A timestamp marks each snapshot. The SDL simulator uses
explicitly virtual telemetry. WIFI DIAG neither changes
radio configuration nor transmits wireless frames.

**Host Scanner fixes**

TCP connection attempts now use explicit short deadlines.
Leaving the scanner preserves an existing WiFi association.
Touch controls cover Back, CSV export and Rescan, and rescanning
clears the prior host selection to avoid stale indexes.

**WiFi Deauth and Fire: accurate status reporting**

Transmit attempts and accepted API calls are no longer
presented as verified over-the-air packet delivery.
This is a status-display correction, not a claim that
unsupported ESP-IDF frame types now work.

**Validation**

Added regression checks for passive-only diagnostics,
host scanner behavior, transmission labels and simulator
Refresh screenshots. The existing Biscuit 26-app
screenshot smoke matrix is retained. The release is tagged
only after firmware, simulator and host tests pass on the
exact current main commit.

### What is new in 1.16.9

Host Scanner: now finds hosts that refuse the connection (TCP RST)
rather than only hosts with port 80 open. Also checks port 443.
On a typical LAN this detects routers, NAS boxes and IoT devices
that do not serve HTTP.

Fire — Select BLE device: added live BLE scan fallback. When no
BLE targets are in the database, Fire now runs a 3-second BLE
scan automatically (same as the WiFi live-scan fallback added in
v1.16.6 for AP targets). Discovered devices are added to TargetDB
and shown in the list immediately.

### What is new in 1.16.8

Evil Portal: restored full original Biscuit implementation.
Credential capture is back — submitted usernames and passwords
are logged to `/crossplay/creds.csv` on the SD card and shown
live on the display (count + last captured pair). Free SSID
input via keyboard (default "Free WiFi"). Custom HTML templates
from `/crossplay/portals/*.html` are loaded alongside the
built-in fake WiFi Login page.

AP Cloner: removed lab-only restriction that blocked cloning
any AP not named `X4PRO-LAB-*`. Now clones any selected AP
from the scan list.

### What is new in 1.16.7

Fire app: touch input now works on hardware. All hint-bar
buttons and list rows respond to capacitive touch (previously
only physical buttons worked on the X4 Pro).

Captive Portal: new "Credential harvester" template. Serves
a fake network-authentication page; submitted passwords are
captured in a 6-entry ring buffer and shown live on the
device display. Uses POST /harvest endpoint; victim is
redirected back after 5 s to look like a failed reconnect.

### What is new in 1.16.6

Fire app: all six grayed-out [X] attacks now work on fresh boot.
`loadTargetList()` falls back to a live `WiFi.scanNetworks()` scan
when the TargetDB cache is empty, so AP-targeted attacks (deauth,
rogue AP, handshake capture, PMKID, Evil Twin, auth flood) are
selectable without running WiFi Scanner first.

New attacks added: Evil Twin (DNS wildcard + captive portal on
port 80), BLE Clone (captures manufacturer AD payload and
replays at ~6 Hz), BLE Enumerate (connects to target BLE device
and dumps GATT service UUIDs).

Fix: removed incorrect `IRAM_ATTR` from `FireActivity::captureCallback`
(WiFi promiscuous callbacks run in WiFi task context, not ISR —
IRAM_ATTR was consuming IRAM unnecessarily).

### What is new in 1.16.5

Biscuit apps: all 11 remaining apps (Network Change, USB HID,
Credential Viewer, AP History Logger, Vendor OUI, Vehicle Finder,
WiFi Heatmap, Perimeter Watch, Signal Triangulation, SSID Channel,
Beacon Test) now use `tappedAlwaysHintButton` so the bottom bar tap
zone matches the always-drawn hint bar. Includes simulator
hardware stubs and lab-safety rules from the
`feature/biscuit-simulator-hardware` branch.

### What is new in 1.16.4

Fix: button hints no longer appear on reader screens (home,
settings, etc.) on the X4 Pro. The check now uses the
compile-time `BoardConfig::hasTouch()` instead of the runtime
`gpio.hasTouch()`, which could return false if the GT911 touch
controller did not answer on boot.

### What is new in 1.16.3

Touch button hints: all three themes (Base, Lyra, RoundedRaff) now
draw their button-hint bar on touch devices instead of leaving it
blank. A new `tappedHintButton(tapX, tapY, renderer)` helper on
`BaseTheme` maps a tap to button 1–4 (or 0 for a miss), accounting
for the current screen orientation.

### What is new in 1.16.2

Touch fix: the three apps missing touch in 1.16.1 (Clock,
Device Info, OTP Generator) now respond to touch. All list
apps now use the correct theme-aware row step and proper
pagination so tapping any row on any page selects the right
item. RoundedRaff users are no longer affected by the 6px
gap mismatch.

### What is new in 1.16.1

Touch input for all 17 biscuit apps. Every app in
src/apps_local/ now responds to capacitive touch alongside
buttons: row taps for menus and lists, area taps for actions,
and coordinate-mapped taps for grids (calculator keypad,
Morse dot/dash halves).

### What is new in 1.16.0

62 apps ported from [biscuit](https://github.com/yattsu/biscuit)
across five batches, plus simulator and build-system work to keep
all of them building and testable without hardware.

**Passive WiFi / RF recon (Batch A)**

Probe Sniffer, Crowd Density, Deauth Detector, Packet Monitor,
Network Monitor, Net Change, Device Fingerprinter, AP History
Logger, Wardriving, WiFi Heatmap, Signal Triangulation, Vendor OUI,
WiFi Creds QR, Tracker Detector, Perimeter Watch, Credential
Viewer, Barcode Generator, Key Copier.

**Active wireless tools (Batch B)**

Beacon Flood, AP Cloner, BLE Spam, Captive Portal, WiFi Deauth,
Fire, SSID Channel, AirTag Spoof, BLE Beacon, BLE Keyboard,
USB HID, Dead Drop, Mesh Chat, Bulletin Board.

**BLE and network utilities (Batch C)**

BLE Scanner, BLE Proximity, BLE Contact Exchange, DNS Lookup,
Host Scanner, HTTP Client, mDNS Browser, Ping, WiFi Connect,
Vehicle Finder.

**Offline utilities (Batch D)**

Calculator, Cipher Tools, Clock, Countdown, Device Info,
Morse Code, OTP Generator, Password Manager, QR Generator,
SD File Browser, Unit Converter.

**Security utilities (Batch E)**

Steganography, SD Encryption, Security PIN, Quick Wipe,
Screen Decoy, QR TOTP, USB Mass Storage.

All hardware-only apps (Batches A–C) are excluded from the
simulator build via `#if !defined(SIMULATOR)` and require the
X4 Pro's ESP32-S3 WiFi/BLE stack. Batches D and E run fully
in the simulator.

### What is new in 1.15.1

A polish release on top of 1.15.0: the Tarot app, the WiFi Scanner
and the German translations.

**Tarot**

- Reliable navigation: a visible control bar with three labelled
  zones (meaning, draw, history) replaces the old hidden tap halves,
  and tapping the card no longer draws a new one by accident.
- Cards are dealt face down and turned over to read, with a drawn
  card back that also shows the deck before you draw.

**WiFi Scanner**

- Touch control: tap a network for its details, tap to leave the
  detail, signal and channel views.

**Other**

- The Authenticator's empty, locked and set-up screens no longer run
  their heading and body together ("NO ACCOUNTSAdd a TOTP...").
- 31 German strings that showed in English are translated: the
  frontlight panel, Developer Mode, OPDS filters and more.

PLAY NEARBY games remain: Chess, Checkers, Connect Four, Yahtzee,
Knucklebones, Battleship, Jaipur, Sea Salt and Toy Battle.

### Install

- USB full image: `crossplay-<version>-x4pro-full.bin`
- OTA app image: `firmware.bin`
