#!/usr/bin/env python3
"""Tests für pflege.py mit selbst gebauten EPUBs."""

import csv
import io
import os
import tempfile
import unittest
import zipfile
from contextlib import redirect_stdout
from pathlib import Path
from unittest import mock

import pflege

CONTAINER = """<?xml version="1.0"?>
<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">
<rootfiles><rootfile full-path="OPS/content.opf" media-type="application/oebps-package+xml"/></rootfiles></container>"""

BLURB = "Eine junge Frau erbt ein Haus am Meer und findet darin Briefe, die alles verändern, was sie über ihre Familie wusste. " * 3


def epub(pfad, metadaten, seiten):
    pfad.parent.mkdir(parents=True, exist_ok=True)
    items = "".join(f'<item id="s{i}" href="s{i}.xhtml" media-type="application/xhtml+xml"/>' for i in range(len(seiten)))
    refs = "".join(f'<itemref idref="s{i}"/>' for i in range(len(seiten)))
    opf = (
        '<?xml version="1.0" encoding="utf-8"?><package xmlns="http://www.idpf.org/2007/opf" version="2.0">'
        '<metadata xmlns:dc="http://purl.org/dc/elements/1.1/" xmlns:opf="http://www.idpf.org/2007/opf">'
        f"{metadaten}</metadata><manifest>{items}</manifest><spine>{refs}</spine></package>"
    )
    with zipfile.ZipFile(pfad, "w") as z:
        z.writestr("mimetype", "application/epub+zip")
        z.writestr("META-INF/container.xml", CONTAINER)
        z.writestr("OPS/content.opf", opf)
        for i, s in enumerate(seiten):
            z.writestr(f"OPS/s{i}.xhtml", f"<html><head><title>x</title></head><body>{s}</body></html>")


class Regeln(unittest.TestCase):
    def test_jahr(self):
        def j(text, datei=2013):
            return pflege.jahr_bestimmen(text, datei, 2026)[0]

        self.assertEqual(j("Die Originalausgabe erschien 1975.\n© 2011"), 1975)
        self.assertEqual(j("© 1987 by X\n© 1991 der deutschen Ausgabe"), 1987)
        self.assertIsNone(j("© 1817\n© 2013"), "Sammelband mit weit auseinanderliegenden Jahren")
        self.assertIsNone(j("© 2018"), "jünger als die Datei")
        self.assertIsNone(j("Im Jahr 1944 begann alles."))
        self.assertEqual(j("Copyright © 2012 by Rowohlt\nSchrift DejaVu Copyright © 2003 by Bitstream"), 2012)

    def test_autor(self):
        self.assertEqual(pflege.autor_drehen("Berg, Ellen"), "Ellen Berg")
        for bleibt in ("Ellen Berg", "Carroll, L", "Sjöwall, Maj & Wahlöö, Per", "King, Jr.", "A, B, C"):
            self.assertEqual(pflege.autor_drehen(bleibt), bleibt)

    def test_reihe(self):
        r = pflege.reihe_aus_ordner
        self.assertEqual(r("Alex Cross 08 - X"), ("Alex Cross", "8"))
        self.assertEqual(r("Piers Anthony - Die Doppelwelt 2 - X", "Anthony, Piers"), ("Die Doppelwelt", "2"))
        self.assertEqual(r("Dr. Ruth Galloway - 4 - X"), ("Dr. Ruth Galloway", "4"))
        self.assertIsNone(r("Short Stories - Sammelband 5 - X"))
        self.assertIsNone(r("101 Reisen mit der Bahn"))
        self.assertEqual(r("Piers Anthony - Die Doppelwelt 2 - X", "M3679", ["Piers Anthony"]), ("Die Doppelwelt", "2"))
        self.assertEqual(
            r("Maasen, Frank - Finstere Kaiserin 03 - X", "Schuermanns", ["Schürmanns-Maasen, Frank"]),
            ("Finstere Kaiserin", "3"),
        )
        self.assertEqual(
            r("das Original - 010 - X", "STAR GATE", ["STAR GATE - das Original"]), ("STAR GATE - das Original", "10")
        )

    def test_genres(self):
        self.assertEqual(pflege.genres(["Belletristik/Thriller", "moewig 3537"]), ["Thriller"])
        self.assertEqual(pflege.genres(["General Fiction"]), ["Roman"])
        self.assertEqual(pflege.genres(["duisburg"]), [])
        self.assertEqual(pflege.genres(["Märchen"]), ["Märchen"])
        self.assertEqual(pflege.genres(["Krimi", "Steampunk", "Fantasy"]), ["Krimi", "Fantasy", "Steampunk"])
        self.assertEqual(pflege.autor_drehen("Tolkien, J.R.R."), "J.R.R. Tolkien")

    def test_inhaltsverzeichnis_ist_kein_klappentext(self):
        self.assertEqual(pflege.klappentext(["Buch\n" + "\n".join(f"Kapitel {i}" for i in range(60))]), "")


class GoogleBooks(unittest.TestCase):
    INFO = {
        "title": "Am Meer: Roman",
        "authors": ["Ellen Berg"],
        "language": "de",
        "description": BLURB,
        "categories": ["Fiction / Thrillers"],
    }

    def google(self, gesehen, items):
        def holen(url):
            gesehen.append(url)
            return {"items": items}

        return pflege.Google(holen, pause=0)

    def test_titel_braucht_passenden_autor(self):
        gesehen = []
        g = self.google(gesehen, [{"volumeInfo": self.INFO}])
        self.assertEqual(len(g.suchen("", "Am Meer", ["Ellen Berg"])), 1)
        self.assertEqual(g.suchen("", "Am Meer", ["Nora Roberts"]), [])
        self.assertNotIn("Berg", "".join(gesehen), "der Autor wird nicht gesendet")

    def test_fuellt_nur_luecken(self):
        with tempfile.TemporaryDirectory() as tmp:
            pfad = Path(tmp) / "a.epub"
            epub(pfad, "<dc:title>Am Meer</dc:title><dc:creator>Ellen Berg</dc:creator>", ["<p>Text</p>"])
            liste = pflege.aendern(pflege.Buch(pfad), "x", google=self.google([], [{"volumeInfo": self.INFO}]))
        self.assertEqual({(f, h) for f, _, _, h in liste}, {("Klappentext", "Google Books"), ("Genre", "Google Books")})

    def test_kontingent_beendet_abfragen(self):
        def holen(url):
            raise pflege.urllib.error.HTTPError(url, 429, "zu viele", {}, None)

        g = pflege.Google(holen, pause=0)
        self.assertEqual(g.abfrage("isbn:1"), [])
        self.assertEqual(g.abfrage("isbn:2"), [])
        self.assertEqual(g.anfragen, 3)

    def test_isbn(self):
        self.assertTrue(pflege.isbn_gueltig("9783161484100"))
        self.assertFalse(pflege.isbn_gueltig("9783161484101"))


def marc(titel, autor, felder=""):
    return (
        '<record xmlns="http://www.loc.gov/MARC21/slim">'
        f'<datafield tag="245"><subfield code="a">{titel}</subfield></datafield>'
        f'<datafield tag="100"><subfield code="a">{autor}</subfield></datafield>{felder}</record>'
    )


def feld(tag, **unter):
    innen = "".join(f'<subfield code="{k.lstrip("c")}">{v}</subfield>' for k, v in unter.items())
    return f'<datafield tag="{tag}">{innen}</datafield>'


class Nationalbibliothek(unittest.TestCase):
    LINK = "https://services.dnb.de/plus/idn/1/blurb/"

    def dnb(self, gesehen, satz):
        def holen(url):
            gesehen.append(url)
            if url == self.LINK:
                return f"<html><body><div>{BLURB}</div></body></html>".encode()
            return f"<r>{satz}</r>".encode()

        return pflege.Dnb(holen, pause=0)

    def test_falsche_isbn_wird_verworfen(self):
        g = []
        d = self.dnb(g, marc("Herz und Fuß", "Berg, Ellen"))
        self.assertEqual(d.suchen("9783161484100", "Am Meer", ["Ellen Berg"]), [])
        self.assertEqual(len(g), 2, "nach der ISBN noch der Versuch über den Titel")
        self.assertNotIn("Berg", "".join(g))
        d = self.dnb([], marc("\x98Am\x9c Meer", "Roberts, Nora"))
        self.assertEqual(d.suchen("9783161484100", "Am Meer", ["Ellen Berg"]), [])

    def test_zerlegte_umlaute_und_reihennummer(self):
        d = self.dnb([], marc("Die Lo\u0308sung", "Sjo\u0308wall, Maj"))
        self.assertEqual(len(d.suchen("", "Beck 10 - Die Lösung", ["Maj Sjöwall"])), 1)
        self.assertEqual(pflege.ohne_nummer("002 - Helden"), "Helden")
        self.assertEqual(pflege.ohne_nummer("101 Reisen: Europa"), "101 Reisen: Europa")

    def test_autor_aus_dem_ordner(self):
        with tempfile.TemporaryDirectory() as tmp:
            pfad = Path(tmp) / "a.epub"
            epub(pfad, "<dc:title>Am Meer</dc:title><dc:creator>Aufbau</dc:creator>", ["<p>Text</p>"])
            satz = marc("Am Meer", "Berg, Ellen", feld("655", a="Thriller"))
            liste = pflege.aendern(pflege.Buch(pfad), "x", "Berg, Ellen", dnb=self.dnb([], satz))
        self.assertIn(("Genre", "", "Thriller", "DNB"), liste)

    def test_fuellt_luecken(self):
        satz = marc(
            "Am Meer",
            "Berg, Ellen",
            feld("655", a="Krimis, Thriller, Spionage") + feld("856", c3="Inhaltstext", u=self.LINK),
        )
        with tempfile.TemporaryDirectory() as tmp:
            pfad = Path(tmp) / "a.epub"
            epub(pfad, "<dc:title>Am Meer</dc:title><dc:creator>Ellen Berg</dc:creator>", ["<p>Text</p>"])
            liste = pflege.aendern(pflege.Buch(pfad), "x", dnb=self.dnb([], satz))
        werte = {f: (neu, h) for f, _, neu, h in liste}
        self.assertEqual(werte["Genre"], ("Krimi", "DNB"))
        self.assertEqual(werte["Klappentext"][1], "DNB")

    def test_fremde_links_werden_nicht_geladen(self):
        g = []
        satz = marc("Am Meer", "Berg, Ellen", feld("856", c3="Inhaltstext", u="https://example.org/x"))
        d = self.dnb(g, satz)
        self.assertEqual(d.klappentext(d.suchen("", "Am Meer", ["Ellen Berg"])), "")
        self.assertEqual(len(g), 1)

    def test_sammelrubriken(self):
        g = pflege.dnb_genres
        self.assertEqual(g(["Erzählende Literatur"], ["historischer Kriminalroman, Krimi, Monk, Justizthriller"]), ["Krimi"])
        self.assertEqual(g(["Krimis, Thriller, Spionage"], []), ["Krimi"])
        self.assertEqual(g(["Krimis, Thriller, Spionage"], ["Thriller"]), ["Thriller"])
        self.assertEqual(g(["Science Fiction, Fantasy"], []), [])
        self.assertEqual(g(["Science Fiction, Fantasy"], ["Fantasy"]), ["Fantasy"])
        self.assertEqual(g([], ["Liebe", "Armut", "(BISAC Subject Heading)FIC005000"]), [])
        self.assertEqual(g(["Erzählende Literatur: Gegenwartsliteratur ab 1945"], []), ["Roman"])
        self.assertEqual(g([], ["(VLB-WN)1121: Hardcover, Softcover / Belletristik/Krimis, Thriller, Spionage"]), ["Krimi"])


class Lauf(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        self.buch = self.tmp / "books" / "Berg, Ellen" / "Haus 02 - Am Meer" / "am-meer.epub"
        epub(
            self.buch,
            "<dc:title>Am Meer (German Edition)</dc:title><dc:creator>Berg, Ellen</dc:creator>"
            "<dc:subject>moewig 3537</dc:subject><dc:subject>Liebesroman</dc:subject><dc:date>2013-05-01</dc:date>",
            [f"<h1>Über das Buch</h1><p>{BLURB}</p>", "<p>Die Originalausgabe erschien 2009 bei X.</p>"],
        )

    def run_tool(self, *args):
        with redirect_stdout(io.StringIO()):
            return pflege.main([args[0], str(self.tmp / "books"), "--bericht", str(self.tmp / "b.csv"), *args[1:]])

    def test_probelauf_schreibt_nichts(self):
        vorher = self.buch.read_bytes()
        self.assertEqual(self.run_tool("probelauf"), 0)
        self.assertEqual(self.buch.read_bytes(), vorher)
        with open(self.tmp / "b.csv", encoding="utf-8-sig") as f:
            felder = {z["Feld"] for z in csv.DictReader(f, delimiter=";")}
        self.assertEqual(felder, {"Titel", "Autor", "Reihe", "Klappentext", "Genre", "Jahr"})

    def test_schreiben_und_zurueck(self):
        vorher = self.buch.read_bytes()
        sicherung = str(self.tmp / "sicherung")
        self.assertEqual(self.run_tool("schreiben", "--sicherung", sicherung), 0)
        neu = pflege.Buch(self.buch)
        self.assertEqual(pflege.texte(neu.dc("title")[0]), "Am Meer")
        self.assertEqual(pflege.texte(neu.dc("creator")[0]), "Ellen Berg")
        self.assertEqual([pflege.texte(e) for e in neu.dc("subject")], ["Liebe"])
        self.assertEqual(pflege.texte(neu.dc("date")[0]), "2009-01-01")
        self.assertEqual(neu.calibre("calibre:series").getAttribute("content"), "Haus")
        self.assertEqual(neu.calibre("calibre:series_index").getAttribute("content"), "2")
        with zipfile.ZipFile(self.buch) as z:
            erstes = z.infolist()[0]
            self.assertEqual((erstes.filename, erstes.compress_type), ("mimetype", zipfile.ZIP_STORED))
        # Zweiter Lauf ändert nichts und lässt die Sicherung stehen.
        stand = self.buch.read_bytes()
        self.run_tool("schreiben", "--sicherung", sicherung)
        self.assertEqual(self.buch.read_bytes(), stand)
        self.assertEqual(self.run_tool("zurueck", "--sicherung", sicherung), 0)
        self.assertEqual(self.buch.read_bytes(), vorher)

    def test_unlesbarer_ordner_bricht_nicht_ab(self):
        echt = os.scandir

        def scandir(pfad):
            if str(pfad).endswith("kaputt"):
                raise OSError(2, "Name nicht darstellbar", str(pfad))
            return echt(pfad)

        (self.tmp / "books" / "kaputt").mkdir()
        with mock.patch("os.scandir", scandir):
            self.assertEqual(self.run_tool("probelauf"), 0)
        self.assertIn("Unlesbar", (self.tmp / "b.csv").read_text(encoding="utf-8-sig"))

    def test_genre_datei_nur_fuer_luecken(self):
        ohne = self.tmp / "books" / "A" / "B" / "o.epub"
        epub(ohne, "<dc:title>Ohne</dc:title>", ["<p>Text</p>"])
        datei = self.tmp / "m.jsonl"
        datei.write_text(
            '{"pfad": "A/B/o.epub", "genre": "Thriller"}\n'
            '{"pfad": "Berg, Ellen/Haus 02 - Am Meer/am-meer.epub", "genre": "Krimi"}\n',
            encoding="utf-8",
        )
        self.assertEqual(self.run_tool("probelauf", "--genre-datei", str(datei)), 0)
        with open(self.tmp / "b.csv", encoding="utf-8-sig") as f:
            modell = [(z["Datei"], z["neu"]) for z in csv.DictReader(f, delimiter=";") if z["Hinweis"] == "Sprachmodell"]
        self.assertEqual(modell, [(str(Path("A/B/o.epub")), "Thriller")])

    def test_sicherung_nicht_in_bibliothek(self):
        with self.assertRaises(SystemExit):
            self.run_tool("schreiben", "--sicherung", str(self.tmp / "books" / "alt"))

    def test_kaputtes_buch_bricht_nicht_ab(self):
        kaputt = self.tmp / "books" / "X" / "Y" / "z.epub"
        kaputt.parent.mkdir(parents=True)
        kaputt.write_bytes(b"kein zip")
        self.assertEqual(self.run_tool("probelauf"), 1)


if __name__ == "__main__":
    unittest.main()
