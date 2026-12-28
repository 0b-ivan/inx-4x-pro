#!/usr/bin/env python3
"""Tests für reparieren.py mit selbst gebauten kaputten EPUBs."""

import io
import tempfile
import unittest
import zipfile
from contextlib import redirect_stdout
from pathlib import Path
from xml.etree import ElementTree as ET

import pflege
import reparieren

CONTAINER = (
    '<?xml version="1.0"?><container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">'
    '<rootfiles><rootfile full-path="OPS/content.opf" media-type="application/oebps-package+xml"/></rootfiles></container>'
)
NCX_KOPF = '<?xml version="1.0"?><ncx xmlns="http://www.daisy.org/z3986/2005/ncx/" version="2005-1">'


def opf(version="2.0", metadaten="<dc:title>T</dc:title>", mehr="", paket=' xmlns:opf="http://www.idpf.org/2007/opf"'):
    return (
        f'<?xml version="1.0"?><package xmlns="http://www.idpf.org/2007/opf"{paket} version="{version}">'
        f'<metadata xmlns:dc="http://purl.org/dc/elements/1.1/">{metadaten}</metadata><manifest>'
        '<item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/>'
        f'<item id="s0" href="s0.xhtml" media-type="application/xhtml+xml"/>{mehr}</manifest>'
        '<spine toc="ncx"><itemref idref="s0"/></spine></package>'
    )


GUTE_NCX = NCX_KOPF + "<head></head><docTitle><text>T</text></docTitle><navMap></navMap></ncx>"


class Reparatur(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.wurzel = Path(self.tmp.name) / "books"
        self.rel = Path("Zeh, Juli/Zeh, Juli - Corpus Delicti/Corpus .epub")

    def tearDown(self):
        self.tmp.cleanup()

    def bauen(self, o, ncx=GUTE_NCX):
        pfad = self.wurzel / self.rel
        pfad.parent.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(pfad, "w") as z:
            z.writestr("mimetype", "application/epub+zip")
            z.writestr("META-INF/container.xml", CONTAINER)
            z.writestr("OPS/content.opf", o)
            z.writestr("OPS/toc.ncx", ncx)
            z.writestr("OPS/s0.xhtml", "<html/>")
        return pfad

    def lauf(self, o, ncx=GUTE_NCX):
        neu, taten, grund = reparieren.reparieren(self.bauen(o, ncx), self.rel)
        texte = {k.split("/")[-1]: v.decode() for k, v in neu.items()}
        for t in texte.values():
            ET.fromstring(t.encode())
        return texte, taten, grund

    def test_titel_und_version(self):
        texte, _, grund = self.lauf(opf("1.0", "<dc:title/>"))
        self.assertEqual(grund, "")
        self.assertIn('version="2.0"', texte["content.opf"])
        self.assertIn("<dc:title>Corpus Delicti</dc:title>", texte["content.opf"])
        self.assertIn('<?xml version="1.0"', texte["content.opf"])
        self.assertIn("<dc:title>Corpus Delicti</dc:title>", self.lauf(opf(metadaten=""))[0]["content.opf"])

    def test_doppelte_eintraege(self):
        mehr = (
            '<item id="x" href="s0.xhtml" media-type="application/xhtml+xml"/>'
            '<item id="s0" href="b.jpg" media-type="image/jpeg"/>'
        )
        o = self.lauf(opf(mehr=mehr))[0]["content.opf"]
        self.assertEqual(o.count('href="s0.xhtml"'), 1)
        self.assertIn('id="s0" href="s0.xhtml"', o)
        self.assertIn('id="s0_2" href="b.jpg"', o)

    def test_inhaltsverzeichnis(self):
        ohne_id = NCX_KOPF + (
            "<head></head><docTitle><text>A & B&nbsp;</text/></docTitle><navMap><navPoint playOrder='1'>"
            "<navLabel><text>1</text></navLabel><content src='s0.xhtml'/></navPoint></navMap></ncx>"
        )
        n = self.lauf(opf(), ohne_id)[0]["toc.ncx"]
        self.assertIn('id="nav_reparatur_1"', n)
        leer = self.lauf(opf(), NCX_KOPF + " </ncx>")[0]["toc.ncx"]
        self.assertIn('<content src="s0.xhtml"/>', leer)

    def test_xml_1_1(self):
        o = opf().replace('<?xml version="1.0"?>', '<?xml version="1.1"?>')
        self.assertIn('<?xml version="1.0"', self.lauf(o)[0]["content.opf"])

    def test_fehlendes_praefix(self):
        o = opf(metadaten='<dc:title>T</dc:title><dc:identifier opf:scheme="uuid">1</dc:identifier>', paket="")
        self.assertIn("xmlns:opf=", self.lauf(o)[0]["content.opf"])

    def test_nicht_reparierbar_bleibt(self):
        texte, _, grund = self.lauf(opf(metadaten="<dc:title>T</dc:titel>"))
        self.assertEqual(texte, {})
        self.assertIn("ungültig", grund)

    def test_schreiben_und_zurueck(self):
        pfad = self.bauen(opf("1.0"))
        original = pfad.read_bytes()
        liste = Path(self.tmp.name) / "liste.txt"
        liste.write_text(f"{self.rel}\n", encoding="utf-8")
        sicherung = Path(self.tmp.name) / "sicherung"
        bericht = str(Path(self.tmp.name) / "b.csv")
        with redirect_stdout(io.StringIO()):
            args = [str(self.wurzel), "--liste", str(liste), "--bericht", bericht, "--sicherung", str(sicherung)]
            reparieren.main(["probelauf", *args])
            self.assertEqual(pfad.read_bytes(), original)
            reparieren.main(["schreiben", *args])
            self.assertNotEqual(pfad.read_bytes(), original)
            self.assertEqual((sicherung / self.rel).read_bytes(), original)
            pflege.main(["zurueck", str(self.wurzel), "--sicherung", str(sicherung)])
        self.assertEqual(pfad.read_bytes(), original)


if __name__ == "__main__":
    unittest.main()
