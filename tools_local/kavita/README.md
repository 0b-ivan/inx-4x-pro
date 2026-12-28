# Pflege der Buchdaten

`pflege.py` bereinigt die Metadaten direkt in den EPUB-Dateien einer Bibliothek
mit dem Aufbau `Autor/Buchordner/Buch.epub`. Nur Python 3. Ohne `--dnb` und
`--google` geht nichts ins Netz.

## Was geändert wird

| Feld | Regel |
|---|---|
| Titel | „(German Edition)“ und „(Kindle Edition)“ entfallen |
| Autor | „Nachname, Vorname“ wird zu „Vorname Nachname“ |
| Reihe | aus dem Buchordner „Reihe NN - Titel“, nur wenn keine eingetragen ist |
| Klappentext | aus den ersten und letzten Seiten, nur wenn keiner da ist |
| Genre | auf eine feste Liste abgebildet; ohne Zuordnung bleibt alles, wie es ist |
| Jahr | Erstausgabe aus dem Impressum |

Gibt es eine Zuordnung, ersetzt sie **alle** bisherigen Genre-Einträge.

Ein Jahr wird nicht übernommen, wenn es jünger als das bisherige Datum ist, wenn
die Copyright-Jahre mehr als zehn Jahre auseinanderliegen oder wenn nur ein
Copyright vor 1900 dasteht. Das fängt nicht jeden Fehler: Bericht prüfen.

## Deutsche Nationalbibliothek (`--dnb`)

Die ergiebigste Quelle: Verlagsklappentexte und Gattungen, ohne Schlüssel und
ohne Tageslimit, höchstens eine Anfrage pro Sekunde. Sie erfährt ISBN oder
Titel. Ein Treffer zählt nur, wenn Titel **und** Autor passen, auch bei
ISBN-Treffern (in Büchern stehen falsche ISBNs). Rubriken wie „Krimis,
Thriller, Spionage“ zählen nur, wenn kein genaueres Schlagwort da ist.

## Genres aus einem Sprachmodell (`--genre-datei`)

Eine Datei mit je einer Zeile `{"pfad": "Autor/Ordner/Buch.epub", "genre":
"Thriller"}`, anderswo erzeugt. Sie gilt nur für Bücher, die nach allen anderen
Stufen kein Genre haben. „Roman“ und Namen außerhalb der festen Liste werden
ignoriert.

## Google Books (`--google`)

Füllt Klappentext und Genre bei Büchern, denen danach noch etwas fehlt. Google
erfährt die ISBN oder den Titel dieser Bücher. Treffer über den Titel zählen
nur, wenn auch der Autor passt (wird lokal verglichen, nicht gesendet).
Ohne Anmeldung ist das Kontingent knapp; ein kostenloser Schlüssel in
`GOOGLE_BOOKS_KEY` hebt es an.

## Ablauf

```sh
# 1. Probelauf an 200 Büchern, schreibt nichts in die Bibliothek
python3 pflege.py probelauf /books --stichprobe 200 --dnb --bericht bericht.csv

# 2. Erst nach Prüfung des Berichts
python3 pflege.py schreiben /books --stichprobe 200 --dnb --sicherung /backup/books --bericht geschrieben.csv

# Rückgängig
python3 pflege.py zurueck /books --sicherung /backup/books
```

- Die Sicherung braucht im schlimmsten Fall so viel Platz wie die Bibliothek.
- Eine vorhandene Sicherung wird nie überschrieben. `zurueck` ersetzt die
  aktuelle Datei durch dieses Original.
- Kavita überwacht den Ordner und liest geänderte Dateien neu ein. Ob dabei
  Lesefortschritt verloren geht, wenn Bücher zu Reihen zusammengefasst werden,
  ist **nicht geprüft**: erst an wenigen Büchern ausprobieren.
- In Kavita von Hand gesperrte Felder bleiben, wie sie sind.

Tests: `python3 test_pflege.py`

## Kaputte EPUBs reparieren (`reparieren.py`)

Behebt, woran Kavita beim Einlesen scheitert: fehlender Titel (dann aus dem Ordnernamen),
EPUB-Version 1.0, doppelte Einträge im Manifest, Sprungmarken ohne id, unvollständiges oder
leicht ungültiges XML. Verschlüsselte Bücher bleiben unangetastet.

```
python3 reparieren.py probelauf <Bibliothek> --liste liste.txt
python3 reparieren.py schreiben <Bibliothek> --liste liste.txt --sicherung <Ordner>
python3 pflege.py zurueck <Bibliothek> --sicherung <Ordner>
```

`liste.txt` nennt je Zeile ein EPUB relativ zur Bibliothek. Für die Reparatur einen eigenen
Sicherungsordner nehmen, damit `zurueck` nur sie rückgängig macht.
