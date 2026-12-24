# Dictionary

Look up words while reading an EPUB using an offline StarDict dictionary stored on the SD card.

## Supported Format

The reader supports **StarDict** dictionaries. When searching for dictionaries online, look for "StarDict format" or files with `.dict`, `.idx`, and `.ifo` extensions.

A dictionary folder must contain:

- `.idx` — word index (required, **must be uncompressed** — a `.idx.gz` will not work; decompress it on your computer with `gzip -d` first)
- `.dict` or `.dict.dz` — definition data (`.dict.dz` is supported as-is; entries are decompressed on the fly during lookup)
- `.syn` — synonym index (optional; maps alternate spellings and irregular forms to their headword)
- `.ifo` — metadata (optional)

Not supported: dictionaries with 64-bit index offsets (`idxoffsetbits=64` in the `.ifo` — rare, and rejected with an error).

## Wörterbücher per WLAN laden

**Einstellungen → Lesen → Wörterbücher laden** holt den Katalog, zeigt jedes Paket mit Größe und Lizenz und lädt es nach `/dictionaries/<name>/`. Ein Tipp auf ein installiertes Paket löscht es, bei neuem Stand lädt er es neu. Das erste geladene Wörterbuch ist gleich ausgewählt. Ein abgebrochener oder fehlerhafter Download lässt den alten Stand stehen.

Die Pakete baut `tools_local/woerterbuch/build.py` (FreeDict Deutsch ↔ Englisch, GPL; deutsches Wiktionary und die Einleitungen der 100.000 meistgelesenen und bis zu 30.000 weiteren Technikartikel der deutschen Wikipedia, beide CC BY-SA 4.0). Der Workflow „Wörterbücher“ wird von Hand gestartet und hängt sie an das Vorab-Release `woerterbuecher`. Ein eigener Katalog lässt sich beim Bauen der Firmware mit `-DDICT_MANIFEST_URL` setzen.

## Bedienung des Nachschlage-Fensters

Blättern mit Wischen oder Tippen; die Punkte unten zeigen die Seite, ab zehn Seiten steht dort die Zahl. Geschlossen wird mit dem Kreuz, mit einem Tipp auf die Buchseite oder, beim Fenster am unteren Rand, mit einem Wisch nach unten auf der ersten Seite.

## Reiter im Nachschlage-Fenster

Sind mehrere Wörterbücher auf der Karte, zeigt das Fenster je eines als Reiter (höchstens fünf), das in den Einstellungen gewählte zuerst. Ein Tipp auf einen Reiter sucht dasselbe Wort dort. Findet das gewählte Wörterbuch nichts, öffnet sich gleich das erste mit einem Treffer. Die heruntergeladenen Pakete bringen ihren Index fertig mit. Bei selbst kopierten Wörterbüchern dauert das erste Nachschlagen länger, weil das Gerät ihn erst baut.


## Setting Up a Dictionary

1. Copy your dictionary folder(s) to `/dictionaries/` on the SD card — one dictionary per folder, e.g. `/dictionaries/webster/webster.idx` + `webster.dict.dz`. A hidden `/.dictionaries/` folder (dot-prefixed) works the same way, for keeping it out of the file browser.
2. Open **Settings → Reader → Dictionary** on the device.
3. Select a dictionary from the list, or **None** to disable lookups.

The Dictionary setting only appears when at least one usable dictionary folder exists. Folders containing more than one dictionary (multiple `.idx` stems) are skipped as ambiguous.

## Wort nachschlagen

Auf Geräten mit Touchscreen: **lange auf ein Wort drücken**. Die Erklärung erscheint als Fenster über der Seite, das gesuchte Wort bleibt markiert.

- Antippen oder wischen blättert in der Erklärung (linkes Drittel: zurück).
- Antippen neben dem Fenster schließt es und führt zurück zur Seite.
- Ist in den Einstellungen kein Wörterbuch gewählt oder sind die Touch-Bedienelemente des Lesers aus, tut der lange Druck das nicht.

Ohne Touch bleibt der Weg über das Lesemenü (**Look Up**) oder den langen Menüdruck (**Einstellungen → Controls → Long-press Menu** auf „Dictionary“): Wort mit den Tasten wählen und bestätigen.

Die Pakete aus dem Download bringen die Hilfsdateien (`.qidx`, `.sidx`) mit. Bei selbst kopierten Wörterbüchern baut das Gerät sie beim ersten Nachschlagen (und wenn sich `.idx` oder `.syn` ändern). Das dauert bei großen Wörterbüchern einige Sekunden.

### Angestrichene Fachbegriffe

Bekannte IT-Begriffe sind im Text gepunktet unterstrichen. **Ein Tipp** darauf öffnet das Nachschlage-Fenster, sonst blättert ein Tipp wie gewohnt. Abschalten: **Einstellungen → Lesen → Fachbegriffe anstreichen** (ab Werk an). Angestrichen wird nur, wenn ein Wörterbuch gewählt ist und die Touch-Bedienelemente des Lesers an sind.

- Die Liste steckt in der Firmware (`src/util/TermList.h`), dazu die Kurznamen aus dem AWS-Glossar. Bei AWS-Begriffen steht dessen Erklärung als erster Reiter vorn.
- Eigene Begriffe: `/dictionaries/begriffe.txt`, einer pro Zeile. Kürzel aus Großbuchstaben zählen nur in Großschreibung.
- Bei Bindestrich-Wörtern („DNS-Server“) ist nur das bekannte Glied angestrichen und wird nachgeschlagen. Begriffe aus mehreren Wörtern und Zusammenschreibungen („Containerplattform“) werden nicht erkannt.
- Was das Fenster erklärt, hängt vom Wörterbuch-Paket ab. Wo das Wikipedia-Paket unter einem Begriff den falschen Artikel führt, schlägt das Gerät den richtigen nach (`src/util/TermAliases.h`).

### Wie gesucht wird

1. **Direkter Treffer**, Groß- und Kleinschreibung von ASCII-Buchstaben ist egal, Satzzeichen am Rand werden ignoriert.
2. **Synonyme** aus der `.syn`-Datei, falls das Wörterbuch eine mitbringt.
3. **Wortformen**: Bei Büchern mit Sprache Deutsch werden Umlaute am Wortanfang, Beugungen, Partizipien und Steigerungen zurückgeführt („Häuser“ → „Haus“, „gemacht“ → „machen“). Sonst gelten die englischen Regeln („stories“ → „story“).
4. **Getrennte Wörter**: Ein am Zeilenende getrenntes Wort wird zusammengesetzt gesucht. Trennungen über den Seitenumbruch erkennt das Gerät nicht.

Komposita werden nicht zerlegt, und unregelmäßige Formen („ging“) findet nur eine `.syn`-Datei.

## Where to find dictionaries

> credit to https://github.com/koreader/koreader/wiki/Dictionary-support for the list.

- The [reader.dict](https://www.reader-dict.com) (ex "BoboTiG/ebook-reader-dict") project provides StarDict version of daily dumps of [Wiktionary](https://www.wiktionary.org/) monolingual dictionaries for a variety of languages. It also provides [non-free multilingual](https://www.reader-dict.com) dictionaries.
- The [WikDict](https://www.wikdict.com) project provides free bilingual dictionaries based on [Wiktionary](https://www.wiktionary.org/) for a lot of language pairs. StarDict versions can be [downloaded from here](https://download.wikdict.com/dictionaries/stardict/).
- The [`Vuizur/Wiktionary-Dictionaries`](https://github.com/Vuizur/Wiktionary-Dictionaries) repository contains dictionaries based on [Wiktionary](https://www.wiktionary.org/) from many languages to English, including English-English.
- The [DictInfo](https://www.dictinfo.com/) website provides outdated monolingual dictionaries based on [Wiktionary](https://www.wiktionary.org/).
- The [Firedict site](https://tuxor1337.frama.io/firedict/dictionaries.html) contains a list of freely available dictionaries.
- [wiktionary_stardict](https://xxyzz.github.io/wiktionary_stardict/): update monthly.
- [Fictionaries](https://fictionary.gumroad.com/) provides dictionaries for various speculative fiction books and series.
- [World Factbooks Archive](https://github.com/MilkMp/CIA-World-Factbooks-Archive-1990-2025) provides 36 years of CIA's World Factbook dictionaries in StarDict format.
- [StarDict-Hebrew](https://github.com/Uri-Tauber/StarDict-Hebrew) Hebrew-English StarDict versions of Babylon dictionaries.
