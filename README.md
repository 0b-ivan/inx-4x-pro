<h1 align="center">
  <img src="site/assets/logo.svg#gh-light-mode-only" width="72" alt="CrossPlay"><img src="site/assets/logo-dark.svg#gh-dark-mode-only" width="72" alt="CrossPlay"><br>
  CrossPlay
</h1>

<p align="center">
  Firmware für den <strong>Xteink X4 Pro</strong>: E-Book-Reader, Spiele, Lernkarten und Werkzeuge.
</p>

<p align="center">
  <a href="https://inx-4x-pro.mjcn5ngxfq-5f3.workers.dev">Im Browser ausprobieren</a> &middot;
  <a href="https://inx-4x-pro.mjcn5ngxfq-5f3.workers.dev/#get">Installieren</a> &middot;
  <a href="https://github.com/0b-ivan/inx-4x-pro/releases">Releases</a>
</p>

<p align="center">
  <a href="https://github.com/0b-ivan/inx-4x-pro/actions/workflows/crossplay-ci.yml"><img src="https://github.com/0b-ivan/inx-4x-pro/actions/workflows/crossplay-ci.yml/badge.svg?branch=main" alt="Build-Status von main"></a>
</p>

<p align="center">
  <img src="site/assets/shots/home.png" width="240" alt="Startbildschirm">
  <img src="site/assets/shots/chess.png" width="240" alt="Schach">
  <img src="site/assets/shots/study.png" width="240" alt="Lernkarte">
</p>

Ein privates Projekt, öffentlich nutzbar, **ohne Support-Versprechen**.

## Installieren

Nur für den X4 Pro (ESP32-S3). X4 und X3 sind ESP32-C3: Diese Images dort nicht
flashen, nimm [CrossPoint](https://crosspointreader.com/).

**Im Browser:** [die Projektseite](https://inx-4x-pro.mjcn5ngxfq-5f3.workers.dev/#get)
öffnen (Chrome oder Edge am Computer), Gerät anstecken, installieren.

**Von Hand:** `crossplay-<version>-x4pro-full.bin` aus den
[Releases](https://github.com/0b-ivan/inx-4x-pro/releases) laden, dann:

```bash
pip install esptool
esptool.py --chip esp32s3 --baud 921600 write_flash 0x0 crossplay-<version>-x4pro-full.bin
```

**Update:** am Gerät unter **Settings → Check for updates**, oder `firmware.bin`
auf die SD-Karte kopieren. Das `-full.bin` ist nur für USB.

Die SD-Karte bleibt unberührt. Zurück geht es, indem du CrossPoint darüber
flashst. Wenn etwas schiefgeht: [docs/fix-bricked-xteink.md](docs/fix-bricked-xteink.md).

## Was drauf ist

Die Oberfläche startet auf Englisch. Unter **Settings → System → Language** lässt
sie sich auf Deutsch umstellen. Spiele und Systemmenüs sind übersetzt, viele Apps
behalten ihren englischen Namen. Unten stehen die englischen Namen.

| Bereich | Enthalten |
| --- | --- |
| Spiele | Chess, Battleship, Cards Whatever (in Entwicklung), Connections, Solitaire, D&Diagrams, Insider, Jaipur, Sea Salt, Murdle, Checkers, Connect Four, Yahtzee, Knucklebones, Minesweeper, Sudoku, Tarot, Toy Battle, Forehead, Trivia, Wavelength |
| Lesen und Lernen | EPUB-Reader, Study (Anki mit FSRS), Hacker News, xkcd, RSS Reader, Instapaper, Get Books (OPDS), Player |
| Alltag | Authenticator, Calculator, Clock, Countdown, Unit Converter, QR Generator, QR TOTP, Barcode Gen, OTP Generator, Password Manager, Morse Code, Cipher Tools, Steganography, SD File Browser, SD Encryption, Security PIN, Quick Wipe, Screen Decoy, USB Storage, USB HID, Device Info |
| Netzwerk | WiFi Scanner, WiFi Connect, WiFi Diag, WiFi Creds QR, WiFi Heatmap, Ping, DNS Lookup, Host Scanner, HTTP Client, mDNS Browser, Network Monitor, Net Change, Packet Monitor, AP History, Vendor OUI, Dev Fingerprint, Probe Sniffer, Crowd Density, Deauth Detector, SSID Channel |
| Bluetooth und Ortung | BLE Scanner, BLE Proximity, BLE Contact, BLE Beacon, BLE Keyboard, Tracker Detect, Perimeter Watch, Wardriving, Triangulation, Vehicle Finder, Key Copier, Cred Viewer |
| Aktive Funktionen | Beacon Flood, AP Cloner, Captive Portal, WiFi Deauth, BLE Spam, AirTag Spoof, Dead Drop, Mesh Chat, Bulletin Board, Fire |

Die aktiven Funkfunktionen sind nur für eigene Netze und Geräte gedacht.

Über **PLAY NEARBY** spielen zwei Geräte ohne Router und ohne Kopplung
gegeneinander: Chess, Checkers, Connect Four, Yahtzee, Knucklebones,
Battleship, Jaipur, Sea Salt und Toy Battle.

Study-Sync mit Anki ist vorerst abgeschaltet. Decks kommen über die
[Study-Seite](https://inx-4x-pro.mjcn5ngxfq-5f3.workers.dev/study/) auf die Karte.

## Dienste von außen

Nicht alles läuft auf eigener Infrastruktur. Diese Funktionen hängen an fremden
Servern und fallen aus, wenn der Betreiber sie abschaltet:

| Funktion | Server |
| --- | --- |
| Instapaper | Bridge von CrossPlay (`read.crossplay.ma-r-s.com`). Du meldest dich dort mit deinem Konto an. |
| Trivia, englische Fragen | Download aus den Releases von [CrossPlay](https://github.com/ma-r-s/crossplay) |
| Connections | Rätsel von [Eyefyre/NYT-Connections-Answers](https://github.com/Eyefyre/NYT-Connections-Answers) |
| Schriften nachladen | Releases von [crosspoint-fonts](https://github.com/crosspoint-reader/crosspoint-fonts) |
| Sync des Lesefortschritts (nur mit Konto) | Server von [CrossPoint](https://crosspointreader.com/), in den Einstellungen änderbar |
| Get Books | ab Werk [Project Gutenberg](https://www.gutenberg.org/), eigene OPDS-Kataloge lassen sich eintragen |

## HTTPS und eigene Zertifikate

Jede HTTPS-Verbindung (Updates, Downloads, OPDS, Synchronisation) prüft das
Zertifikat und den Hostnamen. Eingebaut sind die großen öffentlichen
Zertifizierungsstellen. Für einen Server mit eigener CA oder selbst signiertem
Zertifikat lege das Wurzelzertifikat als PEM nach `/.crosspoint/tls-roots.pem`
auf die SD-Karte und starte das Gerät neu. Das Zertifikat muss den Namen oder die
IP enthalten, unter der du den Server ansprichst. Die Study- und
Instapaper-Bridge nutzen stattdessen `/study/.bridge-roots.pem`.

Server mit Zertifikaten von Go Daddy oder Starfield (Wurzel „G2“) gehen derzeit
nicht.

## Bauen

```bash
pio run -e x4pro              # Firmware
pio run -e simulator_x4_pro   # Desktop-Simulator (SDL2)
./scripts_local/check.sh      # Host-Tests und Builds
```

### Releases

Jeder Merge auf `main` wird veröffentlicht, sobald Build und Tests grün sind und
sich die Firmware geändert hat. Reine Doku-, Projektseiten- oder CI-Änderungen
erzeugen kein Release. PRs werden nur gebaut und geprüft.

Die Version folgt aus dem Titel des Squash-Commits: `feat` hebt die
Nebenversion, `!` die Hauptversion, alles andere die Patchversion. Wer die
Version oder die Release-Notes selbst bestimmen will, erhöht im PR
`[crossplay] version` in `platformio.ini` und schreibt den passenden Abschnitt
in `docs/release-notes.md`.

Ohne Kabel flashen: am Gerät **Settings → System → Developer Mode** einschalten,
siehe [docs/developer-mode.md](docs/developer-mode.md).

| Pfad | Inhalt |
| --- | --- |
| `src/apps_local/` | Spiele und Apps |
| `lib/`, `src/` | Reader und Plattform |
| `site/` | Projektseite (Cloudflare Worker), siehe [site/README.md](site/README.md) |
| `server/` | Eigene Dienste |
| `docs/` | Doku, Einstieg: [shelf.md](docs/shelf.md), [building-apps.md](docs/building-apps.md) |

## Herkunft und Lizenz

[MIT](LICENSE). Das Projekt baut auf der Arbeit anderer auf:

- [CrossPoint Reader](https://github.com/crosspoint-reader/crosspoint-reader)
  (Dave Allie und die CrossPoint-Mitwirkenden): Reader, EPUB-Engine, Sync,
  Dateibrowser und Netzwerk. Die ursprüngliche README liegt unter
  [docs/crosspoint-readme.md](docs/crosspoint-readme.md).
- [CrossPlay](https://github.com/ma-r-s/crossplay) (Mario Ruiz): die Spiele-
  und App-Sammlung, auf der diese Firmware aufsetzt.
- [Inx](https://github.com/obijuankenobiii/inx) (obijuankenobiii): Das
  Repository begann als Fork davon.
- [FreeInk SDK](https://freeink.org/): liegt unter `freeink-sdk/`.

xkcd-Comics von Randall Munroe,
[CC BY-NC 2.5](https://xkcd.com/license.html). Die Connections-Rätsel gehören der
New York Times und werden nicht mitgeliefert. Schriften: Jersey 25 und
Instrument Serif (SIL OFL). Die Spielenamen sind Marken ihrer Inhaber; Sea Salt
& Paper stammt von Bruno Cathala und Théo Rivière (Bombyx), Toy Battle von Paolo
Mori und Alessandro Zucchini (Repos Production). Keine Verbindung zu diesen
Rechteinhabern.
