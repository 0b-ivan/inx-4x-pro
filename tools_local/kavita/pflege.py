#!/usr/bin/env python3
"""Bereinigt die Metadaten einer EPUB-Bibliothek (Aufbau: Autor/Buchordner/Buch.epub).

    python3 pflege.py probelauf /books --bericht bericht.csv
    python3 pflege.py schreiben /books --sicherung /backup/books --bericht bericht.csv
    python3 pflege.py zurueck   /books --sicherung /backup/books

Der Probelauf schreibt nichts in die Bibliothek. "schreiben" legt vor jeder
Änderung das Original in der Sicherung ab. Nur Standardbibliothek. Ohne --dnb
und --google geht nichts ins Netz; damit erfahren die Deutsche
Nationalbibliothek bzw. Google ISBN oder Titel der Bücher, denen Klappentext
oder Genre fehlt.
"""

import argparse
import collections
import csv
import datetime
import html
import json
import os
import posixpath
import random
import re
import shutil
import sys
import tempfile
import time
import unicodedata
import urllib.error
import urllib.request
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path
from urllib.parse import quote, unquote
from xml.dom import minidom

DC = "http://purl.org/dc/elements/1.1/"

# Reihenfolge zählt: der erste Treffer gewinnt, "Roman" ist der Auffangfall.
GENRES = [
    ("Thriller", r"thrill|spannung"),
    ("Krimi", r"krimi|detektiv"),
    ("Fantasy", r"fantasy"),
    ("Paranormal", r"paranormal|vampir"),
    ("Science-Fiction", r"science.?fiction|sci-fi"),
    ("Historisch", r"histori"),
    ("Liebe", r"liebesroman|romance|romantik|\bliebe\b"),
    ("Horror", r"horror|grusel"),
    ("Steampunk", r"steampunk"),
    ("Dystopie", r"dystop"),
    ("Mystery", r"mystery"),
    ("Märchen", r"märchen|fairy.?tale"),
    ("Sagen und Mythen", r"\bsagen\b|mytholog|\bmyth"),
    ("Klassiker", r"klassiker|classics?\b"),
    ("Abenteuer", r"abenteuer|adventure"),
    ("Western", r"\bwestern\b"),
    ("Humor", r"humor|satire|komödie|comedy"),
    ("Lyrik", r"lyrik|gedichte|poetry"),
    ("Drama", r"\bdramat?\b|theaterstück"),
    ("Reise", r"reisebericht|reiseführer|\btravel\b"),
    ("Kinder und Jugend", r"kinderbuch|jugendbuch|young adult|juvenile"),
    ("Biografie", r"biogra[fp]|memoir|erinnerungen"),
    ("Erzählungen", r"erzählungen|kurzgeschichten|short stories"),
    ("Ratgeber", r"ratgeber|self.?help|lebenshilfe"),
    ("Kochen", r"kochbuch|kochen|cooking"),
    ("Sachbuch", r"sachbuch|non.?fiction|sachliteratur"),
    ("Roman", r"roman\b|belletristik|fiction|contemporary|gegenwartsliteratur"),
]

REIHE = re.compile(r"^(.+?)\s+_?(\d{1,3})_?\s+- ")
TITELZUSATZ = re.compile(r"\s*\((?:German|Kindle) Edition\)", re.I)
KLAPPEN_KOPF = re.compile(
    r"(?:^|\n)[ \t]*(?:Über (?:dieses|das) Buch|Klappentext|Zum Buch|Das Buch|Kurzbeschreibung|Zum Inhalt|Inhaltsangabe|Buch)[ \t]*:?[ \t]*\n",
    re.I,
)
KLAPPEN_ENDE = re.compile(r"\n(?:Der Autor|Die Autorin|Über den Autor|Über die Autorin|Autor\b|Impressum|Inhalt\b)")
JAHR = r"(1[5-9]\d\d|20\d\d)"
# Ausdrückliche Angaben zur ersten Ausgabe.
JAHR_ERSTAUSGABE = re.compile(
    r"(?:Originalausgabe|Originaltitel|Titel der [\wäöü]*\s?Originalausgabe|Erstausgabe|Erstveröffentlichung|erstmals|zuerst)"
    r"[^\n]{0,100}?\b" + JAHR + r"\b",
    re.I,
)
JAHR_COPYRIGHT = re.compile(r"(?:©|\(c\)|Copyright)[^\n\d]{0,60}?\b" + JAHR + r"\b", re.I)
# Die Lizenz einer eingebetteten Schrift hat ein eigenes Copyright-Jahr.
SCHRIFTZEILE = re.compile(r"(?i)bitstream|dejavu|\bfonts?\b|\bschrift(?:art|lizenz)?\b|typeface")
# Größerer Abstand zwischen Copyright-Jahren deutet auf Sammelband oder Fremdangabe.
MAX_STREUUNG = 10


def jahr_bestimmen(text, dateijahr, heute):
    """(Jahr, Sicherheit) der Erstausgabe aus dem Impressum, sonst (None, Grund)."""

    def gueltig(j):
        return 1450 <= j <= heute and (dateijahr is None or j <= dateijahr)

    text = "\n".join(z for z in text.split("\n") if not SCHRIFTZEILE.search(z))

    erst = [int(j) for j in JAHR_ERSTAUSGABE.findall(text) if gueltig(int(j))]
    if erst:
        return min(erst), "Erstausgabe genannt"
    cr = [int(j) for j in JAHR_COPYRIGHT.findall(text) if gueltig(int(j))]
    if not cr:
        return None, ""
    if max(cr) - min(cr) > MAX_STREUUNG:
        return None, "Copyright-Jahre widersprüchlich"
    if min(cr) < 1900:
        return None, "Copyright vor 1900"
    return min(cr), "Copyright"


def klappentext(seiten):
    for text in seiten:
        kopf = KLAPPEN_KOPF.search(text)
        if not kopf:
            continue
        rest = KLAPPEN_ENDE.split(text[kopf.end():])[0].strip()
        # Ein Inhaltsverzeichnis besteht aus kurzen Zeilen, ein Klappentext nicht.
        zeilen = [z for z in rest.split("\n") if z.strip()]
        if len(rest) >= 200 and zeilen and sum(map(len, zeilen)) / len(zeilen) >= 60:
            if len(rest) > 1500:
                rest = rest[:1500].rsplit(" ", 1)[0] + " …"
            return rest
    return ""


def genres(werte):
    gefunden = []
    for name, muster in GENRES:
        if any(re.search(muster, w, re.I) for w in werte):
            gefunden.append(name)
    # "Roman" ist nur dann eine Aussage, wenn nichts Genaueres passt.
    if len(gefunden) > 1 and "Roman" in gefunden:
        gefunden.remove("Roman")
    return gefunden[:5]


def woerter(text):
    """Die Wörter eines Namens in Vergleichsform (ü = ue)."""
    text = unicodedata.normalize("NFC", text).lower()
    for a, b in (("ä", "ae"), ("ö", "oe"), ("ü", "ue"), ("ß", "ss")):
        text = text.replace(a, b)
    return re.findall(r"[^\W_]+", text)


def reihe_aus_ordner(ordner, autorenordner="", autoren=()):
    """(Reihe, Band) aus "Reihe NN - Titel", sonst None."""
    treffer = REIHE.match(ordner)
    if not treffer:
        return None
    reihe = treffer.group(1).strip(" -_")
    # Steht als Autor "Ordner - Reihe" im Buch, gehört der Ordnername zur Reihe.
    ganz = woerter(autorenordner) + woerter(reihe)
    voll = next((a for a in autoren if autorenordner and woerter(a) == ganz), "")
    if voll:
        reihe = voll
    else:
        # "Autor - Reihe": der Autor gehört nicht in den Reihennamen.
        vorn, trenner, rest = reihe.partition(" - ")
        namen = set(woerter(autorenordner)).union(*(woerter(a) for a in autoren))
        reihe_im_autor = any(woerter(a)[: len(woerter(reihe))] == woerter(reihe) for a in autoren)
        if trenner and woerter(vorn) and set(woerter(vorn)) <= namen and not reihe_im_autor:
            reihe = rest.strip(" -_")
    if not reihe or re.search(r"(?i)\b(sammelband|short stories)\b", reihe):
        return None
    return reihe, str(int(treffer.group(2)))


def autor_drehen(name):
    """'Berg, Ellen' -> 'Ellen Berg'. Alles Mehrdeutige bleibt, wie es ist."""
    teile = [t.strip() for t in name.split(",")]
    if len(teile) != 2 or not all(teile) or re.search(r"[;&/_]| und | and ", name):
        return name
    if re.fullmatch(r"(?i)(jr|sr|ii|iii|iv|ph\.?d|md)\.?", teile[1]) or len(teile[0].split()) > 3:
        return name
    # Ein abgeschnittener Vorname ("Carroll, L") wird gedreht nicht besser.
    if len(teile[1]) == 1:
        return name
    return f"{teile[1]} {teile[0]}"


def isbn_gueltig(z):
    z = z.upper()
    if re.fullmatch(r"97[89]\d{10}", z):
        return sum(int(c) * (1 if i % 2 == 0 else 3) for i, c in enumerate(z)) % 10 == 0
    if re.fullmatch(r"\d{9}[\dX]", z):
        return sum((10 if c == "X" else int(c)) * (10 - i) for i, c in enumerate(z)) % 11 == 0
    return False


def isbn_finden(buch):
    """ISBN aus den Metadaten, sonst aus dem Impressum."""
    kandidaten = [texte(e) for e in buch.dc("identifier")]
    kandidaten += re.findall(r"ISBN[^\n\d]{0,10}([\d][\d \-–]{8,20}[\dXx])", "\n".join(buch.seiten))
    for k in kandidaten:
        ziffern = re.sub(r"(?i)^(urn:)?isbn:?|[ \-–]", "", k)
        if isbn_gueltig(ziffern):
            return ziffern
    return ""


def schluessel(text):
    """Vergleichsform: ohne Untertitel, Klammern, Umlaute und Satzzeichen."""
    # Die DNB liefert Umlaute zerlegt (o + Trema), Bücher meist zusammengesetzt.
    text = unicodedata.normalize("NFC", text)
    text = re.split(r"[:(\[]| [-–] ", text)[0].lower()
    for a, b in (("ä", "ae"), ("ö", "oe"), ("ü", "ue"), ("ß", "ss")):
        text = text.replace(a, b)
    return re.sub(r"[^a-z0-9]", "", text)


class Google:
    """Sucht bei Google Books nach ISBN oder Titel. Mehr wird nicht gesendet."""

    URL = "https://www.googleapis.com/books/v1/volumes?maxResults=10&country=DE&q="

    def __init__(self, holen=None, pause=1.0):
        self.holen = holen or self._holen
        self.pause = pause
        self.anfragen = 0
        self.gesperrt = ""

    def _holen(self, url):
        # Ein eigener Schlüssel (kostenlos) hebt das knappe Kontingent ohne Anmeldung an.
        key = os.environ.get("GOOGLE_BOOKS_KEY")
        if key:
            url += "&key=" + quote(key)
        with urllib.request.urlopen(url, timeout=20) as antwort:
            return json.load(antwort)

    def abfrage(self, q):
        for versuch in range(3):
            if self.gesperrt:
                return []
            time.sleep(self.pause * (1 + versuch * 4))
            self.anfragen += 1
            try:
                return self.holen(self.URL + quote(q)).get("items", [])
            except urllib.error.HTTPError as e:
                if e.code not in (429, 500, 503):
                    self.gesperrt = f"HTTP {e.code}"
                elif versuch == 2:
                    self.gesperrt = f"HTTP {e.code}, Kontingent erschöpft?"
            except (OSError, ValueError):
                if versuch == 2:
                    return []
        return []

    def suchen(self, isbn, titel, autoren):
        """Passende Einträge. Treffer über den Titel brauchen auch den Autor."""
        if isbn:
            treffer = [t.get("volumeInfo", {}) for t in self.abfrage("isbn:" + isbn)]
            if treffer:
                return treffer
        soll = schluessel(titel)
        if len(soll) < 4 or not autoren:
            return []
        passend = []
        for t in self.abfrage('intitle:"%s"' % re.split(r"[:(]", titel)[0].strip()):
            info = t.get("volumeInfo", {})
            if schluessel(info.get("title", "")) == soll and autor_passt(autoren, info.get("authors", [])):
                passend.append(info)
        return passend


def aus_google(buch, google, braucht_text, braucht_genre):
    titel = buch.dc("title")
    autoren = [texte(a) for a in buch.dc("creator")]
    sprachen = [texte(e)[:2].lower() for e in buch.dc("language")]
    sprache = "en" if sprachen[:1] == ["en"] else "de"
    treffer = google.suchen(isbn_finden(buch), texte(titel[0]) if titel else "", autoren)
    text, kategorien = "", []
    for info in treffer:
        beschreibung = info.get("description", "").strip()
        if braucht_text and not text and len(beschreibung) >= 100 and info.get("language") == sprache:
            text = beschreibung
        if braucht_genre and not kategorien:
            # "Fiction" allein sagt nichts, das wäre fast jeder Roman.
            kategorien = [g for g in genres(info.get("categories", [])) if g != "Roman"]
    return text, kategorien


MARC = "{http://www.loc.gov/MARC21/slim}"
# Aus den freien Schlagwörtern zählen nur ganze Gattungsbegriffe: "Liebe" oder
# "Mord" beschreiben dort das Thema, nicht die Gattung.
GATTUNGEN = {
    "abenteuerroman", "autobiografie", "biografie", "dystopie", "erzählungen", "fantasy", "historischer roman",
    "horror", "jugendbuch", "kinderbuch", "klassiker", "kochbuch", "krimi", "kriminalroman", "liebesroman",
    "lyrik", "märchen", "mystery", "ratgeber", "satire", "science fiction", "science-fiction", "steampunk",
    "thriller", "western",
}
# Buchhandelsrubriken, die mehrere Genres zusammenwerfen: (Muster, ihre Genres,
# Ersatz, wenn kein Einzelbegriff entscheidet).
SAMMELRUBRIKEN = [
    (r"krimis?, thriller", ["Krimi", "Thriller"], ["Krimi"]),
    (r"science.?fiction, fantasy|fantasy, science.?fiction", ["Science-Fiction", "Fantasy"], []),
]


def dnb_genres(gattung, schlagworte):
    """Genres aus dem Gattungsfeld (655) und den Schlagwörtern eines Treffers."""
    einzeln, sammel = [], []
    for wert, ist_gattung in [(w, True) for w in gattung] + [(w, False) for w in schlagworte]:
        if wert.startswith("(VLB-WN)") and "/" in wert:
            wert = wert.split("/", 1)[1].rsplit("Belletristik/", 1)[-1]
        elif wert.startswith("("):
            continue  # Produktform, Zielgruppe und reine Codes
        rubrik = next((r for r in SAMMELRUBRIKEN if re.search(r[0], wert, re.I)), None)
        if rubrik:
            sammel.append(rubrik)
        elif ist_gattung:
            einzeln.append(wert)
        else:
            # Manche Sätze packen alle Schlagwörter in ein Feld.
            einzeln += [t.strip() for t in re.split(r"[,;]", wert) if t.strip().lower() in GATTUNGEN]
    gefunden = genres(einzeln)
    for _, enthalten, ersatz in sammel:
        if not set(enthalten) & set(gefunden):
            gefunden += ersatz
    if not gefunden and any(w.startswith("Erzählende Literatur") for w in gattung + schlagworte):
        gefunden = ["Roman"]
    return gefunden[:5]


def autor_passt(autoren, gefunden):
    """Steht ein Nachname aus dem Buch bei den gefundenen Autoren?"""
    nachnamen = {schluessel(a.split(",")[0] if "," in a else a.split()[-1]) for a in autoren if a.strip()}
    namen = schluessel(" ".join(gefunden).replace("-", ""))
    return any(n and n in namen for n in nachnamen)


def ohne_nummer(titel):
    """'Alex Cross 8 - Mauer' -> 'Mauer', '002 - Helden' -> 'Helden', sonst unverändert."""
    treffer = re.match(r"(?:[^:()]*?\s)??\d{1,3}\s*(?:[-–:]\s+)(\S.+)$", titel)
    return treffer.group(1) if treffer else titel


class Dnb:
    """Sucht im Katalog der Deutschen Nationalbibliothek. Gesendet werden ISBN oder Titel."""

    URL = (
        "https://services.dnb.de/sru/dnb?version=1.1&operation=searchRetrieve"
        "&recordSchema=MARC21-xml&maximumRecords=20&query="
    )
    TEXT_HOSTS = ("https://services.dnb.de/", "https://deposit.dnb.de/")

    def __init__(self, holen=None, pause=1.0):
        self.holen = holen or self._holen
        self.pause = pause
        self.anfragen = 0
        self.gesperrt = ""

    def _holen(self, url):
        anfrage = urllib.request.Request(url, headers={"User-Agent": "kavita-pflege"})
        with urllib.request.urlopen(anfrage, timeout=30) as antwort:
            return antwort.read()

    def abrufen(self, url):
        for versuch in range(3):
            if self.gesperrt:
                return None
            time.sleep(self.pause * (1 + versuch * 4))
            self.anfragen += 1
            try:
                return self.holen(url)
            except urllib.error.HTTPError as e:
                if e.code == 404:
                    return None
                if e.code in (401, 403) or (e.code == 429 and versuch == 2):
                    self.gesperrt = f"HTTP {e.code}"
            except OSError:
                pass
        return None

    def saetze(self, q):
        roh = self.abrufen(self.URL + quote(q))
        if not roh:
            return []
        try:
            return list(ET.fromstring(roh).iter(MARC + "record"))
        except ET.ParseError:
            return []

    @staticmethod
    def werte(satz, tag, code="a"):
        # U+0098/U+009C klammern in MARC den Artikel ein, der beim Sortieren nicht zählt.
        return [
            unicodedata.normalize("NFC", u.text.replace("\x98", "").replace("\x9c", "").strip())
            for f in satz.findall(MARC + "datafield")
            if f.get("tag") == tag
            for u in f.findall(MARC + "subfield")
            if u.get("code") == code and u.text
        ]

    def suchen(self, isbn, titel, autoren):
        """Sätze, bei denen Titel und Autor zum Buch passen, auch bei ISBN-Treffern."""
        kern = ohne_nummer(titel)
        soll = {schluessel(t) for t in (titel, kern)}
        soll = {s for s in soll if len(s) >= 2}
        if not soll or not autoren:
            return []

        def passt(satz):
            titel_dort = self.werte(satz, "245") + self.werte(satz, "240")
            autoren_dort = self.werte(satz, "100") + self.werte(satz, "700")
            return any(schluessel(t) in soll for t in titel_dort) and autor_passt(autoren, autoren_dort)

        if isbn:
            treffer = [s for s in self.saetze("num=" + isbn) if passt(s)]
            if treffer:
                return treffer
        kurz = re.split(r"[:(]", kern)[0].replace('"', " ").strip()
        return [s for s in self.saetze('tit="%s"' % kurz) if passt(s)]

    def klappentext(self, saetze):
        for satz in saetze:
            for feld in satz.findall(MARC + "datafield"):
                if feld.get("tag") != "856":
                    continue
                unter = {u.get("code"): (u.text or "") for u in feld.findall(MARC + "subfield")}
                url = unter.get("u", "").replace("http://", "https://", 1)
                if unter.get("3") != "Inhaltstext" or not url.startswith(self.TEXT_HOSTS):
                    continue
                roh = self.abrufen(url)
                text = seitentext(roh) if roh else ""
                if len(text) >= 100:
                    return text if len(text) <= 3000 else text[:3000].rsplit(" ", 1)[0] + " …"
        return ""


def aus_dnb(buch, dnb, braucht_text, braucht_genre, autorenordner=""):
    titel = buch.dc("title")
    autoren = [texte(a) for a in buch.dc("creator")]
    # Statt des Autors steht im Buch manchmal der Verlag oder nichts, der Ordner hilft dann.
    autoren = [a for a in autoren + [autorenordner] if a.strip()]
    saetze = dnb.suchen(isbn_finden(buch), texte(titel[0]) if titel else "", autoren)
    sprachen = [texte(e)[:2].lower() for e in buch.dc("language")]
    soll = "eng" if sprachen[:1] == ["en"] else "ger"
    saetze = [s for s in saetze if (dnb.werte(s, "041") or ["ger"])[0] == soll]
    text = dnb.klappentext(saetze) if braucht_text else ""
    gefunden = []
    if braucht_genre:
        gattung = [w for s in saetze for w in dnb.werte(s, "655")]
        schlagworte = [w for s in saetze for tag in ("650", "653", "689") for w in dnb.werte(s, tag)]
        gefunden = dnb_genres(gattung, schlagworte)
    return text, gefunden


def seitentext(roh):
    s = roh.decode("utf-8", "replace")
    s = re.sub(r"(?is)<(head|style|script)\b.*?</\1>", " ", s)
    s = re.sub(r"(?i)</(p|div|h[1-6]|li|tr)>|<br\s*/?>", "\n", s)
    s = html.unescape(re.sub(r"<[^>]+>", "", s))
    s = re.sub(r"[ \t\r\xa0]+", " ", s)
    return re.sub(r"\n\s*\n+", "\n", s).strip()


def texte(knoten):
    return "".join(k.data for k in knoten.childNodes if k.nodeType in (k.TEXT_NODE, k.CDATA_SECTION_NODE)).strip()


class Buch:
    def __init__(self, pfad):
        self.pfad = pfad
        with zipfile.ZipFile(pfad) as z:
            container = minidom.parseString(z.read("META-INF/container.xml"))
            self.opf_name = container.getElementsByTagNameNS("*", "rootfile")[0].getAttribute("full-path")
            self.dom = minidom.parseString(z.read(self.opf_name))
            self.meta = self.dom.getElementsByTagNameNS("*", "metadata")[0]
            manifest = {
                i.getAttribute("id"): i.getAttribute("href") for i in self.dom.getElementsByTagNameNS("*", "item")
            }
            spine = [r.getAttribute("idref") for r in self.dom.getElementsByTagNameNS("*", "itemref")]
            namen = set(z.namelist())
            basis = posixpath.dirname(self.opf_name)
            pfade = [posixpath.normpath(posixpath.join(basis, unquote(manifest.get(i, "")))) for i in spine]
            vorn, hinten = pfade[:6], pfade[6:][-2:]
            self.seiten = [seitentext(z.read(p)) for p in vorn + hinten if p in namen]

    def dc(self, name):
        return self.meta.getElementsByTagNameNS(DC, name)

    def calibre(self, name):
        for m in self.meta.getElementsByTagNameNS("*", "meta"):
            if m.getAttribute("name") == name:
                return m
        return None

    def neues_dc(self, name, wert):
        if not self.meta.getAttribute("xmlns:dc") and not self.dom.documentElement.getAttribute("xmlns:dc"):
            self.meta.setAttribute("xmlns:dc", DC)
        e = self.dom.createElementNS(DC, f"dc:{name}")
        e.appendChild(self.dom.createTextNode(wert))
        self.meta.appendChild(e)

    def neues_meta(self, name, wert):
        # Gleiches Präfix wie <metadata>, damit opf:-Dokumente gültig bleiben.
        praefix = f"{self.meta.prefix}:" if self.meta.prefix else ""
        e = self.dom.createElementNS(self.meta.namespaceURI, praefix + "meta")
        e.setAttribute("name", name)
        e.setAttribute("content", wert)
        self.meta.appendChild(e)


def aendern(buch, ordner, autorenordner="", heute=None, google=None, dnb=None, modell=""):
    """Ändert die Metadaten im Speicher und liefert [(Feld, alt, neu, Hinweis)]."""
    heute = heute or datetime.date.today().year
    liste = []

    titel = buch.dc("title")
    if titel:
        alt = texte(titel[0])
        neu = TITELZUSATZ.sub("", alt).strip()
        if neu and neu != alt:
            titel[0].firstChild.data = neu
            while len(titel[0].childNodes) > 1:
                titel[0].removeChild(titel[0].lastChild)
            liste.append(("Titel", alt, neu, ""))

    for autor in buch.dc("creator"):
        alt = texte(autor)
        neu = autor_drehen(alt)
        if neu != alt:
            autor.firstChild.data = neu
            while len(autor.childNodes) > 1:
                autor.removeChild(autor.lastChild)
            liste.append(("Autor", alt, neu, ""))

    treffer = reihe_aus_ordner(ordner, autorenordner, [texte(a) for a in buch.dc("creator")])
    if treffer and buch.calibre("calibre:series") is None:
        reihe, band = treffer
        buch.neues_meta("calibre:series", reihe)
        alter_index = buch.calibre("calibre:series_index")
        if alter_index is not None:
            alter_index.setAttribute("content", band)
        else:
            buch.neues_meta("calibre:series_index", band)
        liste.append(("Reihe", "", f"{reihe} {band}", "aus Ordnername"))

    beschreibung = buch.dc("description")
    alt_text = re.sub(r"<[^>]+>", "", texte(beschreibung[0])) if beschreibung else ""
    subjekte = list(buch.dc("subject"))
    alte = [t for t in (texte(e) for e in subjekte) if t]
    neue = genres(alte)
    quelle = "vorhandene Genres"
    # "Roman" allein ist so ungenau, dass eine Angabe der DNB besser ist.
    ungenau = neue in ([], ["Roman"])
    dnb_text, dnb_gefunden = "", []
    if dnb and (len(alt_text) <= 50 or ungenau):
        dnb_text, dnb_gefunden = aus_dnb(buch, dnb, len(alt_text) <= 50, ungenau, autorenordner)

    if len(alt_text) <= 50:
        # Der Verlagstext aus dem Katalog ist verlässlicher als der aus dem Buch geratene.
        neu = dnb_text or klappentext(buch.seiten)
        if neu:
            for e in list(beschreibung):
                e.parentNode.removeChild(e)
            buch.neues_dc("description", neu)
            liste.append(("Klappentext", alt_text, neu, "DNB" if dnb_text else "aus Buchtext"))

    if dnb_gefunden and dnb_gefunden != ["Roman"]:
        neue, quelle = dnb_gefunden, "DNB"
    if not neue:
        titeltext = texte(titel[0]) if titel else ""
        neue = genres([titeltext])
        quelle = "aus Titel"
    if not neue and dnb_gefunden:
        neue, quelle = dnb_gefunden, "DNB"
    # Ohne Zuordnung bleiben die alten Einträge stehen.
    if neue and neue != alte:
        for e in subjekte:
            e.parentNode.removeChild(e)
        for g in neue:
            buch.neues_dc("subject", g)
        liste.append(("Genre", "; ".join(alte), "; ".join(neue), quelle))

    if google:
        beschreibung = buch.dc("description")
        braucht_text = not beschreibung or len(re.sub(r"<[^>]+>", "", texte(beschreibung[0]))) <= 50
        braucht_genre = not genres([texte(e) for e in buch.dc("subject")])
        if braucht_text or braucht_genre:
            text, kategorien = aus_google(buch, google, braucht_text, braucht_genre)
            if text:
                for e in list(beschreibung):
                    e.parentNode.removeChild(e)
                buch.neues_dc("description", text)
                liste.append(("Klappentext", "", text, "Google Books"))
            if kategorien:
                alte = [texte(e) for e in buch.dc("subject")]
                for e in list(buch.dc("subject")):
                    e.parentNode.removeChild(e)
                for g in kategorien:
                    buch.neues_dc("subject", g)
                liste.append(("Genre", "; ".join(alte), "; ".join(kategorien), "Google Books"))

    # Letzte Stufe: die Vermutung eines Sprachmodells, nur wenn sonst kein Genre da ist.
    if modell and not genres([texte(e) for e in buch.dc("subject")]):
        alte = [texte(e) for e in buch.dc("subject")]
        for e in list(buch.dc("subject")):
            e.parentNode.removeChild(e)
        buch.neues_dc("subject", modell)
        liste.append(("Genre", "; ".join(alte), modell, "Sprachmodell"))

    # Das Änderungsdatum der Datei bleibt, wo es ist.
    daten = [d for d in buch.dc("date") if d.getAttribute("opf:event") != "modification"]
    alt = texte(daten[0]) if daten else ""
    dateijahr = int(alt[:4]) if re.match(r"(1[5-9]|20)\d\d", alt) else None
    if dateijahr and dateijahr > heute:
        dateijahr = None
    jahr, sicherheit = jahr_bestimmen("\n".join(buch.seiten), dateijahr, heute)
    if jahr and jahr != dateijahr:
        for e in list(daten):
            e.parentNode.removeChild(e)
        buch.neues_dc("date", f"{jahr}-01-01")
        liste.append(("Jahr", str(dateijahr or ""), str(jahr), sicherheit))
    elif sicherheit and not jahr:
        liste.append(("Jahr", str(dateijahr or ""), "", f"nicht geändert: {sicherheit}"))
    return liste


def schreiben(buch, sicherung):
    """Legt das Original ab und ersetzt die OPF im EPUB in einem Schritt."""
    sicherung.parent.mkdir(parents=True, exist_ok=True)
    # Eine vorhandene Sicherung ist das Original und wird nie überschrieben.
    if not sicherung.exists():
        teil = sicherung.with_name(sicherung.name + ".teil")
        shutil.copy2(buch.pfad, teil)
        os.replace(teil, sicherung)
    fd, neu = tempfile.mkstemp(dir=buch.pfad.parent, suffix=".tmp")
    os.close(fd)
    try:
        with zipfile.ZipFile(buch.pfad) as alt, zipfile.ZipFile(neu, "w") as z:
            for info in alt.infolist():
                daten = buch.dom.toxml(encoding="utf-8") if info.filename == buch.opf_name else alt.read(info)
                z.writestr(info, daten)
        with zipfile.ZipFile(neu) as z:
            if z.testzip():
                raise zipfile.BadZipFile("Prüfsumme der neuen Datei stimmt nicht")
        stat = buch.pfad.stat()
        os.chmod(neu, stat.st_mode)
        try:
            os.chown(neu, stat.st_uid, stat.st_gid)
        except (AttributeError, PermissionError):
            pass
        os.replace(neu, buch.pfad)
    finally:
        if os.path.exists(neu):
            os.remove(neu)


def genre_datei(pfad):
    """{Buchpfad: Genre} aus JSON-Zeilen mit "pfad" und "genre" (etwa von einem Sprachmodell)."""
    erlaubt = {name for name, _ in GENRES} - {"Roman"}  # "Roman" sagt nichts
    ergebnis = {}
    with open(pfad, encoding="utf-8") as f:
        for zeile in f:
            if zeile.strip():
                eintrag = json.loads(zeile)
                if eintrag.get("genre") in erlaubt:
                    ergebnis[eintrag["pfad"]] = eintrag["genre"]
    return ergebnis


def buecher(wurzel, unlesbar=None):
    """Alle EPUBs. Ordner, die sich nicht lesen lassen, landen in "unlesbar"."""
    unlesbar = [] if unlesbar is None else unlesbar
    gefunden = []
    for ordner, _, dateien in os.walk(wurzel, onerror=unlesbar.append):
        gefunden += [Path(ordner) / d for d in dateien if d.lower().endswith(".epub")]
    return sorted(gefunden)


def lauf(args):
    wurzel = args.bibliothek.resolve()
    echt = args.befehl == "schreiben"
    if echt:
        ziel = args.sicherung.resolve()
        if ziel == wurzel or wurzel in ziel.parents:
            sys.exit("Die Sicherung darf nicht in der Bibliothek liegen (Kavita würde sie einlesen).")
    unlesbar = []
    alle = buecher(wurzel, unlesbar)
    if args.stichprobe:
        alle = sorted(random.Random(args.saat).sample(alle, min(args.stichprobe, len(alle))))
    zahlen, fehler = collections.Counter(), 0
    google = Google() if args.google else None
    dnb = Dnb() if args.dnb else None
    vermutet = genre_datei(args.genre_datei) if args.genre_datei else {}
    with open(args.bericht, "w", newline="", encoding="utf-8-sig") as f:
        bericht = csv.writer(f, delimiter=";")
        bericht.writerow(["Datei", "Feld", "alt", "neu", "Hinweis"])
        for fehlt in unlesbar:
            bericht.writerow([fehlt.filename, "Unlesbar", "", "", fehlt.strerror])
        for pfad in alle:
            rel = pfad.relative_to(wurzel)
            try:
                buch = Buch(pfad)
                autorenordner = rel.parts[0] if len(rel.parts) > 1 else ""
                liste = aendern(buch, pfad.parent.name, autorenordner, google=google, dnb=dnb, modell=vermutet.get(rel.as_posix(), ""))
                if echt and any(neu for _, _, neu, _ in liste):
                    schreiben(buch, args.sicherung / rel)
            except Exception as e:  # ein kaputtes Buch darf den Lauf nicht abbrechen
                fehler += 1
                bericht.writerow([rel, "Fehler", "", "", f"{type(e).__name__}: {e}"])
                continue
            for feld, alt, neu, hinweis in liste:
                bericht.writerow([rel, feld, alt, neu, hinweis])
                if neu:
                    zahlen[feld] += 1
    print(f"{len(alle)} Bücher, {fehler} Fehler, {'geschrieben' if echt else 'Probelauf, nichts geändert'}")
    if unlesbar:
        print(f"  {len(unlesbar)} Ordner nicht lesbar, deren Bücher fehlen (siehe Bericht)")
    for feld, n in zahlen.most_common():
        print(f"  {feld:12} {n}")
    if dnb:
        print(f"  DNB: {dnb.anfragen} Abrufe")
        if dnb.gesperrt:
            print(f"  DNB abgebrochen: {dnb.gesperrt}")
    if google:
        print(f"  Google Books: {google.anfragen} Anfragen")
        if google.gesperrt:
            print(f"  Google Books abgebrochen: {google.gesperrt}")
    print(f"Bericht: {args.bericht}")
    return 1 if fehler else 0


def zurueck(args):
    n = 0
    for pfad in buecher(args.sicherung):
        ziel = args.bibliothek / pfad.relative_to(args.sicherung)
        if not ziel.parent.is_dir():
            print(f"übersprungen, Ordner fehlt: {ziel}")
            continue
        teil = ziel.with_name(ziel.name + ".teil")
        shutil.copy2(pfad, teil)
        os.utime(teil)  # neue Änderungszeit, damit Kavita die Datei neu einliest
        os.replace(teil, ziel)
        n += 1
    print(f"{n} Bücher zurückgespielt")
    return 0


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("befehl", choices=["probelauf", "schreiben", "zurueck"])
    p.add_argument("bibliothek", type=Path)
    p.add_argument("--sicherung", type=Path, help="Ordner außerhalb der Bibliothek für die Originale")
    p.add_argument("--bericht", type=Path, default=Path("bericht.csv"))
    p.add_argument("--dnb", action="store_true", help="Lücken über die Nationalbibliothek füllen (sendet ISBN oder Titel)")
    p.add_argument("--genre-datei", type=Path, help="JSON-Zeilen mit pfad und genre, nur für Bücher ohne Genre")
    p.add_argument("--google", action="store_true", help="Lücken über Google Books füllen (sendet ISBN oder Titel)")
    p.add_argument("--stichprobe", type=int, default=0, help="nur so viele zufällige Bücher")
    p.add_argument("--saat", type=int, default=1, help="gleiche Zahl, gleiche Stichprobe")
    args = p.parse_args(argv)
    if not args.bibliothek.is_dir():
        p.error(f"kein Ordner: {args.bibliothek}")
    if args.befehl != "probelauf" and not args.sicherung:
        p.error("--sicherung fehlt")
    return zurueck(args) if args.befehl == "zurueck" else lauf(args)


if __name__ == "__main__":
    sys.exit(main())
