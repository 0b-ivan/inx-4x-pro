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
  <img src="docs/images/readme/home.png" width="240" alt="Startseite „Lesen“ mit Leiste für Lesen, Spiele, Apps und Einstellungen">
  <img src="docs/images/readme/games.png" width="240" alt="Spiele nach Kategorien">
  <img src="docs/images/readme/chess.png" width="240" alt="Schach">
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

**Update:** am Gerät unter **Einstellungen → System → Nach Updates suchen**, oder `firmware.bin`
auf die SD-Karte kopieren. Das `-full.bin` ist nur für USB.

Die SD-Karte bleibt unberührt. Zurück geht es, indem du CrossPoint darüber
flashst. Wenn etwas schiefgeht: [docs/fix-bricked-xteink.md](docs/fix-bricked-xteink.md).

## Bedienung

Bedient wird per Touch. Die Leiste unten wechselt zwischen **Lesen**, **Spiele**,
**Apps** und **Einstellungen**. Zeilen tippst du direkt an, zurück geht es oben
links oder durch Wischen vom linken Rand, und in Listen wischst du zum Blättern.

Die Oberfläche ist ab Werk deutsch. Eine andere Sprache wählst du unter
**Einstellungen → System → Sprache**. Einige Namen und Inhalte bleiben
englisch.

## Was drauf ist

| Bereich | Enthalten |
| --- | --- |
| Spiele allein | Connections, Solitaire, D&Diagrams, Murdle, Minesweeper, Sudoku, Tarot, Trivia, Randwelt (Rollenspiel, gelesene Seiten treiben die Aufträge an), S&F |
| Spiele zu zweit | Schach, Schiffe versenken, Jaipur, Sea Salt, Dame, Vier gewinnt, Kniffel, Knucklebones, Toy Battle |
| Spiele in der Runde | Cards Whatever (in Entwicklung), Insider, Forehead, Wavelength |
| Lesen und Lernen | EPUB-Reader, Study (Anki mit FSRS), Hacker News, XKCD, RSS-Leser, ntfy-Benachrichtigungen, Bücher laden (OPDS), Instapaper |
| Werkzeuge | Profil, Rechner, Uhr, Countdown, Einheiten, Geräteinfo, Morsecode, Barcode, QR-Code, SD-Dateien, Schlüsselkopie, USB HID, USB-Speicher |
| Sicherheit | Authenticator, Passwörter, OTP-Generator, TOTP per QR, Zugangsdaten, Verschlüsseln, SD-Verschlüsselung, Steganografie, PIN-Schutz, Schnelllöschen, Tarnbild |
| WLAN | Netzwerke suchen, WLAN verbinden, WLAN-Diagnose, WLAN per QR, WLAN-Heatmap, Netzwechsel, Netzmonitor, Paketmonitor, AP-Verlauf, SSID-Kanal, Hersteller (OUI), Geräteerkennung, Probe-Sniffer, Personendichte, Deauth-Wächter, Umfeldwache, Ortung, Fahrzeugfinder, Wardriving |
| Bluetooth | BLE-Suche, BLE-Nähe, BLE-Kontakte, BLE-Tastatur, Tracker-Finder |
| Netzwerk und Chat | Status der eigenen Dienste, Ping, DNS-Abfrage, Host-Scanner, HTTP-Client, mDNS Browser, Mesh-Chat, Schwarzes Brett, Toter Briefkasten |
| Funk-Tests | Beacon Flood, AP-Klon, Anmeldeportal, WLAN-Deauth, BLE Beacon, BLE Spam, Airtag Spoof, Fire |

**S&F** ist ein kleiner Begleiter für einen eigenen Shakes-&-Fidget-Server. Er
zeigt auf sechs Seiten, was im Spiel los ist (Restzeiten, Held, Taverne,
Ausrüstung, Festung, Sonstiges). Der Stand kommt über WLAN und bleibt auf der
SD-Karte, lässt sich also auch ohne Netz ansehen. In der Taverne kannst du
Aufträge annehmen, abholen und Bier kaufen, jeweils erst nach einer Nachfrage.
Bier kostet 1 Pilz. Ein Auftrag wird nur abgeholt, wenn er fertig ist, Zeit
kauft der Reader nie ab. Fehlt die Antwort auf eine Aktion, wiederholt er sie
nicht, sondern bittet dich zu aktualisieren. Du trägst Serveradresse,
Figurname und Passwort ein. Eine Figur hat nur eine Sitzung, die Anmeldung am
Reader meldet dich deshalb im Browser ab. Der Reader meldet sich nie von selbst
neu an. Einen Server bringt das Projekt nicht mit.

Nachsehen geht auch ohne Anmeldung: Unter **Konto** koppelst du den Reader mit
einem Code, den du im Spiel unter Einstellungen, Lesegerät eingibst. Danach
holt er den Stand über einen Zugang, der nur lesen kann, und der Browser bleibt
angemeldet. Gekoppelt legst du unter **Items** auch Ausrüstung an und ab, ohne
Anmeldung: Teil antippen, mit dem getragenen vergleichen, bestätigen. Verkaufen
oder verbrauchen kann der Reader nichts, und im Spiel lässt sich das Ausrüsten
je Gerät sperren. Anmelden musst du dich nur noch für Aufträge und Bier. Der
Server braucht dafür `geraet/api.php`.

Gekoppelt spielt der Reader unter **Held**, **Letzte Kämpfe** auch die letzten
20 Kämpfe Schlag für Schlag nach, mit Lebensbalken und am Ende mit der Beute.
Für die Figuren legst du die Bilder auf die SD-Karte nach
`/shakes/kampfbilder/`, also `zuordnung.json` und darin den Ordner `figuren/`
(1-Bit-PNG). Das Projekt liefert keine Bilder mit. Ohne sie siehst du Namen,
Balken und den Verlauf als Text.

Die aktiven Funkfunktionen sind nur für eigene Netze und Geräte gedacht.

Über **LOKAL SPIELEN** spielen zwei Geräte ohne Router und ohne Kopplung
gegeneinander: Schach, Dame, Vier gewinnt, Kniffel, Knucklebones, Schiffe
versenken, Jaipur, Sea Salt und Toy Battle.

Fest eingebaut ist als Leseschrift nur Noto Serif in 14 pt. Für andere Größen
lädst du unter **Schriften verwalten** einmal **NotoSerif** herunter, für Noto
Sans die Familie **NotoSansExtended**. Ohne diese Dateien zeigen Reader und
Study alles in Noto Serif 14.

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
| Bücher laden | ab Werk [Project Gutenberg](https://www.gutenberg.org/), eigene OPDS-Kataloge lassen sich eintragen |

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

Ohne Kabel flashen: am Gerät **Einstellungen → System → Entwicklermodus** einschalten,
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
