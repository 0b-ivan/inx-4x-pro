#!/usr/bin/env python3
"""Prototyp: Querverweise zwischen EPUBs berechnen und als Bewertungsseite ausgeben.

    python3 verweise.py <Ordner mit EPUBs>                    # Verfahren "modell"
    python3 verweise.py <Ordner> --verfahren woerter          # ohne Installation

Die EPUBs werden nur gelesen. Ausgabe ist eine einzelne HTML-Datei.
"""

import argparse
import collections
import html
import json
import math
import posixpath
import random
import re
import sys
import zipfile
import zlib
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import unquote
from xml.etree import ElementTree

MODELL = "intfloat/multilingual-e5-small"
MIN_ZEICHEN = 300
MAX_ZEICHEN = 1200
# Fachbegriffe fallen in einer Passage oft mehrmals, Allerweltswörter meist nur einmal.
MIN_HAEUFUNG = 1.3
MAX_DATEI = 20 * 1024 * 1024
UEBERSPRINGEN = re.compile(r"(^|[/_.-])(toc|nav|cover|copyright|impressum|index|titlepage|bibliograph)", re.I)
VORSPANN = re.compile(
    r"inhaltsverzeichnis|^inhalt$|konventionen|vorwort|danksagung|impressum|wer (dieses|das) buch|warum wir dieses buch"
    r"|(für wen|was) dieses buch|aufbau des buch|übersicht über die kapitel"
    r"|table of contents|^contents$|preface|foreword|acknowledg|conventions used",
    re.I,
)
URL = re.compile(r"(?:https?://|www\.)\S+")
WORT = re.compile(r"[^\W\d_][\w+-]*[\w+]")
STOPP = set(
    """aber alle allem allen aller alles als also am an ander andere anderen auch auf aus bei beim bereits bis bzw da damit
    dann das dass dein deine dem den denn der des deshalb die dies diese diesem diesen dieser dieses doch dort du durch
    ein eine einem einen einer eines er es etwa etwas euch euer für gegen gibt habe haben hat hier ich ihr ihre im immer in
    ist ja jede jedem jeden jeder jedes jedoch kann kein keine können man mehr mein mit muss nach nicht noch nun nur ob oder
    ohne sehr sein seine sich sie sind so sollte sondern sowie um und uns unter vom von vor wann war waren was weil welche
    wenn werden wie wieder wir wird wo wurde zu zum zur zwar zwischen beispiel kapitel abbildung tabelle seite
    about after all also an and any are as at be because been but by can could do does each for from had has have how if in
    into is it its may more most not of on one only or other our out over should so some such than that the their them then
    there these they this those to up use used using was we were what when where which while who why will with would you
    your chapter figure table page example
    anzahl art weise ihrer ihren ihrem ihres teil fall fälle möglichkeit möglichkeiten problem probleme lösung frage fragen
    ende anfang zeit punkt sinn form reihe menge grund ziel folge bedarf regel seite seiten dinge ding hilfe
    verwendung verfügung abschnitt wert werte projekt status datei dateien bauen benutzer informationen prüfen argument kunden testen maschine betrieb ich jahr jahre abb folgenden folgende sekunden person beispiele""".split()
)


class Absaetze(HTMLParser):
    """Sammelt Textblöcke eines XHTML-Dokuments mit Nummer des <p>-Elements."""

    BLOCK = {"p", "li", "h1", "h2", "h3", "h4", "h5", "h6", "div", "td", "blockquote", "pre", "tr", "br"}
    STUMM = {"script", "style", "head", "nav", "pre"}

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.bloecke = []
        self.ueberschrift = ""
        self._text = []
        self._p = 0
        self._stumm = 0
        self._in_h = False

    def handle_starttag(self, tag, attrs):
        if tag in self.STUMM:
            self._stumm += 1
        if tag in self.BLOCK:
            self._schliessen()
        if tag == "p":
            self._p += 1
        if tag in ("h1", "h2", "h3"):
            self._in_h = True

    def handle_endtag(self, tag):
        if tag in self.STUMM and self._stumm:
            self._stumm -= 1
        if tag in ("h1", "h2", "h3") and self._in_h:
            kopf = " ".join("".join(self._text).split())
            self.ueberschrift = kopf or self.ueberschrift
            self._in_h = False
        if tag in self.BLOCK:
            self._schliessen()

    def handle_data(self, data):
        if not self._stumm:
            self._text.append(data)

    def _schliessen(self):
        if self._in_h:
            return
        text = " ".join("".join(self._text).split())
        self._text = []
        if text:
            self.bloecke.append((self._p, self.ueberschrift, text))

    def close(self):
        super().close()
        self._in_h = False
        self._schliessen()


def lesen(z, name):
    if z.getinfo(name).file_size > MAX_DATEI:
        raise ValueError(f"{name} ist zu groß")
    return z.read(name)


def ist_fliesstext(text):
    """Falsch für Linklisten und Terminal-Ausgaben, die sich nur äußerlich ähneln."""
    if len(URL.findall(text)) >= 3 or sum(map(len, URL.findall(text))) > 0.15 * len(text):
        return False
    return sum(z.isalpha() or z.isspace() for z in text) >= 0.8 * len(text)


def epub_lesen(pfad):
    """Gibt (Titel, Passagen) zurück. Eine Passage fasst Blöcke zu 300 bis 1200 Zeichen zusammen."""
    with zipfile.ZipFile(pfad) as z:
        ns = {
            "c": "urn:oasis:names:tc:opendocument:xmlns:container",
            "o": "http://www.idpf.org/2007/opf",
            "dc": "http://purl.org/dc/elements/1.1/",
        }
        container = ElementTree.fromstring(lesen(z, "META-INF/container.xml"))
        opf_name = container.find(".//c:rootfile", ns).get("full-path")
        opf = ElementTree.fromstring(lesen(z, opf_name))
        titel = (opf.findtext(".//dc:title", default="", namespaces=ns) or pfad.stem).strip()
        manifest = {i.get("id"): i for i in opf.findall("o:manifest/o:item", ns)}
        passagen = []
        for kapitel, ref in enumerate(opf.findall("o:spine/o:itemref", ns)):
            item = manifest.get(ref.get("idref"))
            if item is None or "nav" in (item.get("properties") or ""):
                continue
            href = unquote(item.get("href"))
            if UEBERSPRINGEN.search(href):
                continue
            name = posixpath.normpath(posixpath.join(posixpath.dirname(opf_name), href))
            if name not in z.namelist():
                continue
            parser = Absaetze()
            parser.feed(lesen(z, name).decode("utf-8", "replace"))
            parser.close()
            passagen.extend(p for p in buendeln(parser.bloecke, kapitel) if not VORSPANN.search(p["kopf"]) and ist_fliesstext(p["text"]))
    return titel, passagen


def buendeln(bloecke, kapitel):
    puffer, start, kopf = "", 0, ""
    for absatz, ueberschrift, text in bloecke:
        if puffer and (ueberschrift != kopf or len(puffer) + len(text) > MAX_ZEICHEN):
            if len(puffer) >= MIN_ZEICHEN:
                yield {"kapitel": kapitel, "absatz": start, "kopf": kopf, "text": puffer}
            puffer = ""
        if not puffer:
            start, kopf = absatz, ueberschrift
        start = start or absatz  # Überschriften stehen vor dem ersten <p>
        # Überlange Blöcke werden an Wortgrenzen geteilt.
        puffer = f"{puffer} {text}".strip()
        while len(puffer) > MAX_ZEICHEN:
            schnitt = puffer.rfind(" ", MIN_ZEICHEN, MAX_ZEICHEN)
            schnitt = schnitt if schnitt > 0 else MAX_ZEICHEN
            yield {"kapitel": kapitel, "absatz": start, "kopf": kopf, "text": puffer[:schnitt]}
            puffer = puffer[schnitt:].strip()
    if len(puffer) >= MIN_ZEICHEN:
        yield {"kapitel": kapitel, "absatz": start, "kopf": kopf, "text": puffer}


def woerter(text):
    return [w for w in (m.group(0).lower() for m in WORT.finditer(text)) if w not in STOPP and len(w) > 2]


def tfidf(passagen):
    zaehler = [collections.Counter(woerter(p["text"])) for p in passagen]
    df = collections.Counter(w for z in zaehler for w in z)
    n = len(passagen)
    vektoren = []
    for z in zaehler:
        # Wörter in nur einer Passage verbinden nichts, sehr häufige unterscheiden nichts.
        v = {w: (1 + math.log(c)) * math.log(n / df[w]) for w, c in z.items() if 1 < df[w] <= max(3, n // 10)}
        norm = math.sqrt(sum(x * x for x in v.values())) or 1.0
        vektoren.append({w: x / norm for w, x in v.items()})
    return vektoren


def beste_je_buch(passagen, rangfolge):
    """Der beste Treffer in jedem anderen Buch, aus einer absteigend sortierten Liste."""
    gesehen = set()
    for j, wert in rangfolge:
        if passagen[j]["buch"] not in gesehen:
            gesehen.add(passagen[j]["buch"])
            yield j, wert


def beste_je_paar(passagen, treffer, je_paar):
    """Höchstens je_paar Verweise je Buchpaar, damit zwei ähnliche Bücher nicht alles belegen."""
    belegt = collections.Counter()
    for i, j, wert in treffer:
        schluessel = tuple(sorted((passagen[i]["buch"], passagen[j]["buch"])))
        if belegt[schluessel] < je_paar:
            belegt[schluessel] += 1
            yield i, j, wert


def verweise_woerter(passagen, mindestwert):
    vektoren = tfidf(passagen)
    index = collections.defaultdict(list)
    for i, v in enumerate(vektoren):
        for w, x in v.items():
            index[w].append((i, x))
    for i, v in enumerate(vektoren):
        punkte = collections.defaultdict(float)
        for w, x in v.items():
            for j, y in index[w]:
                if passagen[j]["buch"] != passagen[i]["buch"]:
                    punkte[j] += x * y
        for j, wert in beste_je_buch(passagen, sorted(punkte.items(), key=lambda kv: -kv[1])):
            if wert >= mindestwert:
                yield i, j, wert


def verweise_modell(passagen, mindestwert):
    try:
        import numpy as np
        from sentence_transformers import SentenceTransformer
    except ImportError:
        sys.exit("Für das Verfahren 'modell' fehlt sentence-transformers: ./start.sh benutzen.")
    modell = SentenceTransformer(MODELL)
    v = modell.encode(
        ["passage: " + p["text"] for p in passagen], normalize_embeddings=True, show_progress_bar=True, batch_size=32
    ).astype(np.float32)
    buch = np.array([p["buch"] for p in passagen])
    for ziel in range(int(buch.max()) + 1):
        spalten = np.flatnonzero(buch == ziel)
        for start in range(0, len(passagen), 512):
            werte = v[start : start + 512] @ v[spalten].T
            for zeile, reihe in enumerate(werte):
                k = int(reihe.argmax())
                if buch[start + zeile] != ziel and reihe[k] >= mindestwert:
                    yield start + zeile, int(spalten[k]), float(reihe[k])


def begriffe(passagen, buecher, anzahl=60, zentrale=False):
    """Begriffe, die in mindestens zwei Büchern mehrfach vorkommen und nicht überall stehen."""
    je_buch = collections.defaultdict(collections.Counter)
    in_passagen = collections.Counter()
    schreibung = collections.defaultdict(collections.Counter)
    for p in passagen:
        gesehen = set()
        for m in WORT.finditer(p["text"]):
            w = m.group(0)
            klein = w.lower()
            # Fachbegriffe sind meist großgeschrieben oder Abkürzungen.
            if klein in STOPP or len(w) < 3 and not w.isupper() or w.islower():
                continue
            davor = p["text"][: m.start()].rstrip()
            if (not davor or davor[-1] in ".!?:„“\"") and w[1:].islower():
                continue
            je_buch[klein][p["buch"]] += 1
            schreibung[klein][w] += 1
            gesehen.add(klein)
        in_passagen.update(gesehen)
    n = len(passagen)
    ergebnis = []
    for w, zahlen in je_buch.items():
        stark = [b for b, c in zahlen.items() if c >= 3]
        haeufung = sum(zahlen.values()) / in_passagen[w]
        # Ein Nachschlagewerk braucht gerade die häufigen Begriffe wie "Pod".
        zu_allgemein = not zentrale and (in_passagen[w] > max(10, n * 0.05) or haeufung < MIN_HAEUFUNG)
        if len(stark) < 2 or zu_allgemein:
            continue
        wert = sum(zahlen.values()) * math.log(n / in_passagen[w])
        ergebnis.append((wert, schreibung[w].most_common(1)[0][0], {buecher[b]: c for b, c in zahlen.most_common()}))
    return sorted(ergebnis, key=lambda e: -e[0])[:anzahl]


def paare(treffer):
    """Fasst A→B und B→A zusammen, bester Wert zuerst."""
    beste = {}
    for i, j, wert in treffer:
        schluessel = (min(i, j), max(i, j))
        beste[schluessel] = max(wert, beste.get(schluessel, 0.0))
    return sorted(((i, j, w) for (i, j), w in beste.items()), key=lambda t: -t[2])


SEITE = """<!doctype html><html lang="de"><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>Querverweise: Bewertung</title>
<style>body{font:16px/1.5 system-ui;max-width:70rem;margin:2rem auto;padding:0 1rem}
.paar{border:1px solid #ccc;border-radius:8px;padding:1rem;margin:1rem 0;display:grid;grid-template-columns:1fr 1fr;gap:1rem}
.paar div.w{grid-column:1/-1}button{font:inherit;padding:.3rem 1rem}button.an{background:#000;color:#fff}
small{color:#666}#stand{position:sticky;top:0;background:#fff;padding:.5rem 0;font-weight:600}
table{border-collapse:collapse}td{border-bottom:1px solid #ddd;padding:.2rem .6rem;vertical-align:top}
@media(max-width:40rem){.paar{grid-template-columns:1fr}}</style>
<h1>Querverweise: Bewertung</h1>__KOPF__
<p>Zufällige Auswahl aus allen Verweisen. Ziel: mindestens 14 von 20 nützlich.</p><div id="stand"></div>__PAARE__
<h2>Begriffe in mehreren Büchern</h2><table>__BEGRIFFE__</table>
<script>const n=__ANZAHL__;const K='bewertung-__SCHLUESSEL__';const s=JSON.parse(localStorage.getItem(K)||'{}');
function w(i,v,b){s[i]=v;localStorage.setItem(K,JSON.stringify(s));b.parentNode.querySelectorAll('button').forEach(x=>x.classList.remove('an'));
b.classList.add('an');z()}function z(){const a=Object.values(s);document.getElementById('stand').textContent=
a.filter(x=>x).length+' nützlich, '+a.filter(x=>!x).length+' nicht, '+(n-a.length)+' offen'}
document.querySelectorAll('.paar').forEach((p,i)=>{if(i in s)p.querySelectorAll('button')[s[i]?0:1].classList.add('an')});z()</script></html>"""


def seite(passagen, buecher, auswahl, alle, liste, verfahren):
    def halb(p):
        ort = html.escape(f"{buecher[p['buch']]} · {p['kopf'] or 'Kapitel %d' % p['kapitel']} · Absatz {p['absatz']}")
        text = p["text"][:600] + ("…" if len(p["text"]) > 600 else "")
        return f"<div><small>{ort}</small><p>{html.escape(text)}</p></div>"

    karten = "".join(
        f'<section class="paar">{halb(passagen[i])}{halb(passagen[j])}<div class="w"><button onclick="w({k},true,this)">'
        f'nützlich</button> <button onclick="w({k},false,this)">nicht nützlich</button> '
        f"<small>Ähnlichkeit {wert:.2f}</small></div></section>"
        for k, (i, j, wert) in enumerate(auswahl)
    )
    zeilen = "".join(
        f"<tr><td>{html.escape(b)}</td><td><small>"
        + html.escape(", ".join(f"{t} ({c})" for t, c in in_buechern.items()))
        + "</small></td></tr>"
        for _, b, in_buechern in liste
    )
    kopf = f"<p>{len(buecher)} Bücher, {len(passagen)} Passagen, {alle} Verweise, Verfahren „{verfahren}“.</p>"
    return (
        SEITE.replace("__ANZAHL__", str(len(auswahl)))
        .replace("__SCHLUESSEL__", "%08x" % zlib.crc32(karten.encode()))
        .replace("__KOPF__", kopf)
        .replace("__BEGRIFFE__", zeilen)
        .replace("__PAARE__", karten)
    )


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("ordner", type=Path)
    ap.add_argument("--verfahren", choices=("modell", "woerter"), default="modell")
    ap.add_argument("--mindestwert", type=float, help="Untergrenze, Standard: 0.925 (modell), 0.15 (woerter)")
    ap.add_argument("--je-paar", type=int, default=25, help="Verweise je Buchpaar")
    ap.add_argument("--anzahl", type=int, default=20)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--ausgabe", type=Path, default=Path("verweise.html"))
    args = ap.parse_args(argv)

    buecher, passagen = [], []
    for pfad in sorted(args.ordner.rglob("*.epub")):
        try:
            titel, teile = epub_lesen(pfad)
        except Exception as fehler:  # ein defektes Buch soll den Lauf nicht beenden
            print(f"Übersprungen: {pfad.name}: {fehler}", file=sys.stderr)
            continue
        if not teile:
            print(f"Übersprungen: {pfad.name}: zu wenig Text (oder DRM)", file=sys.stderr)
            continue
        for t in teile:
            t["buch"] = len(buecher)
        buecher.append(titel)
        passagen.extend(teile)
        print(f"{titel}: {len(teile)} Passagen")
    if len(buecher) < 2:
        sys.exit("Es braucht mindestens zwei lesbare EPUBs.")

    mindestwert = args.mindestwert
    if mindestwert is None:
        mindestwert = 0.925 if args.verfahren == "modell" else 0.15
    rechnen = verweise_modell if args.verfahren == "modell" else verweise_woerter
    alle = list(beste_je_paar(passagen, paare(rechnen(passagen, mindestwert)), args.je_paar))
    auswahl = random.Random(args.seed).sample(alle, min(args.anzahl, len(alle)))
    liste = begriffe(passagen, buecher)
    args.ausgabe.write_text(seite(passagen, buecher, auswahl, len(alle), liste, args.verfahren), encoding="utf-8")
    print(json.dumps({"buecher": len(buecher), "passagen": len(passagen), "verweise": len(alle), "begriffe": len(liste)}))
    print(f"Fertig: {args.ausgabe.resolve()}")


if __name__ == "__main__":
    main()
