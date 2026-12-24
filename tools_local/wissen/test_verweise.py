#!/usr/bin/env python3
"""Baut kleine EPUBs und prüft Einlesen, Verweise (Verfahren "woerter") und Ausgabe."""

import contextlib
import io
import tempfile
import unittest
import zipfile
from pathlib import Path

import lexikon
import register
import suche
import verweise

CONTAINER = (
    '<container xmlns="urn:oasis:names:tc:opendocument:xmlns:container">'
    '<rootfiles><rootfile full-path="O/content.opf"/></rootfiles></container>'
)


def epub(pfad, titel, kapitel):
    items = "".join(f'<item id="k{i}" href="k{i}.xhtml"/>' for i in range(len(kapitel)))
    spine = "".join(f'<itemref idref="k{i}"/>' for i in range(len(kapitel)))
    opf = (
        '<package xmlns="http://www.idpf.org/2007/opf"><metadata xmlns:dc="http://purl.org/dc/elements/1.1/">'
        f"<dc:title>{titel}</dc:title></metadata><manifest>{items}</manifest><spine>{spine}</spine></package>"
    )
    with zipfile.ZipFile(pfad, "w") as z:
        z.writestr("META-INF/container.xml", CONTAINER)
        z.writestr("O/content.opf", opf)
        for i, (kopf, absaetze) in enumerate(kapitel):
            koerper = "".join(f"<p>{a}</p>" for a in absaetze)
            z.writestr(f"O/k{i}.xhtml", f"<html><head><title>x</title></head><body><h1>{kopf}</h1>{koerper}</body></html>")


def thema(*woerter):
    return " ".join(f"Der {w} steuert die Anfragen." for w in woerter) * 4


INGRESS = thema("Ingress", "Loadbalancer", "Cluster")
BACKEN = thema("Sauerteig", "Roggen", "Backofen")


class Test(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.ordner = Path(self.tmp.name)
        for n in (1, 2):
            epub(self.ordner / f"b{n}.epub", f"Buch {n} &lt;x&gt;", [("Netz", [INGRESS]), ("Brot", [BACKEN])])
        (self.ordner / "kaputt.epub").write_bytes(b"kein zip")

    def tearDown(self):
        self.tmp.cleanup()

    def test_einlesen(self):
        titel, passagen = verweise.epub_lesen(self.ordner / "b1.epub")
        self.assertEqual(titel, "Buch 1 <x>")
        self.assertEqual([p["kopf"] for p in passagen], ["Netz", "Brot"])
        self.assertEqual(passagen[0]["absatz"], 1)

    def test_lange_bloecke_werden_geteilt(self):
        teile = list(verweise.buendeln([(1, "", "wort " * 1000)], 0))
        self.assertGreater(len(teile), 1)
        self.assertTrue(all(len(t["text"]) <= verweise.MAX_ZEICHEN for t in teile))

    def test_quote_je_buchpaar(self):
        passagen = [{"buch": b} for b in (0, 1, 0, 1, 2)]
        treffer = [(0, 1, 0.99), (2, 3, 0.98), (0, 4, 0.91)]
        self.assertEqual(list(verweise.beste_je_paar(passagen, treffer, 1)), [treffer[0], treffer[2]])

    def test_vorspann_wird_uebersprungen(self):
        epub(self.ordner / "v.epub", "V", [("Vorwort", [INGRESS]), ("Netz", [INGRESS])])
        _, passagen = verweise.epub_lesen(self.ordner / "v.epub")
        self.assertEqual([p["kopf"] for p in passagen], ["Netz"])

    def test_links_und_code_sind_kein_fliesstext(self):
        self.assertTrue(verweise.ist_fliesstext(INGRESS))
        self.assertFalse(verweise.ist_fliesstext("Siehe https://a.example/x https://b.example/y https://c.example/z"))
        self.assertFalse(verweise.ist_fliesstext("$ kubectl get pods -n x | grep 1/1 --> [0] {id: 42};" * 3))

    def test_register(self):
        with contextlib.redirect_stderr(io.StringIO()):
            buecher, passagen = register.einlesen(self.ordner)
        eintraege = dict(register.register(passagen, buecher, 20))
        self.assertEqual({passagen[i]["buch"] for i in eintraege["Ingress"]}, {0, 1})
        self.assertNotIn("</script><b>", register.seite(["</script><b>"], passagen, []))

    def test_register_fasst_beugungen_zusammen(self):
        text = "Ein Cluster Cluster Cluster und drei Clustern Clustern Clustern. " * 3
        passagen = [{"buch": b, "text": text} for b in (0, 1)]
        passagen += [{"buch": 0, "text": "nichts"} for _ in range(40)]
        begriffe = [b for b, _ in register.register(passagen, ["A", "B"], 20)]
        self.assertEqual(begriffe, ["Cluster"])

    def test_erklaerung_steht_vor_erwaehnung(self):
        passagen = [{"text": "Wir nutzen GitOps jeden Tag."}, {"text": "GitOps ist eine Arbeitsweise."}]
        self.assertEqual(suche.rangfolge("was ist gitops?", passagen, [0.85, 0.85]), [1, 0])
        self.assertEqual(suche.zuschlag("was ist ci?", "Alles sehr speziell."), 0.0)

    def test_lexikon_im_stardict_format(self):
        passagen = [{"buch": 0, "kopf": "K", "kapitel": 0, "text": "GitOps ist toll."}]
        artikel = list(lexikon.eintraege(passagen, ["A"], ["GitOps", "Fehlt"], lambda f, k: sorted(k)))
        self.assertEqual([w for w, _ in artikel], ["GitOps"])
        ziel = self.ordner / "lex"
        lexikon.schreiben(ziel, [("zebra", "z"), ("Apfel", "Ä")])
        idx = (ziel / "buecherwissen.idx").read_bytes()
        self.assertEqual(idx, b"Apfel\0" + bytes([0, 0, 0, 0, 0, 0, 0, 2]) + b"zebra\0" + bytes([0, 0, 0, 2, 0, 0, 0, 1]))
        self.assertIn(f"idxfilesize={len(idx)}", (ziel / "buecherwissen.ifo").read_text(encoding="utf-8"))

    def test_lexikon_behaelt_haeufige_begriffe(self):
        passagen = [{"buch": b, "text": "Ein Pod läuft. " * 2} for b in (0, 1) for _ in range(20)]
        self.assertEqual(verweise.begriffe(passagen, ["A", "B"]), [])
        self.assertIn("Pod", [w for _, w, _ in verweise.begriffe(passagen + [{"buch": 0, "text": "x"}], ["A", "B"], zentrale=True)])

    def test_lexikonartikel_hat_fortsetzung_und_fundorte(self):
        gleich = {"buch": 0, "kopf": "K", "kapitel": 0}
        passagen = [{**gleich, "text": "Ein Pod ist eine Einheit."}, {**gleich, "text": "Und noch mehr dazu."}]
        ((_, text),) = lexikon.eintraege(passagen, ["A"], ["Pod"], lambda f, k: k)
        self.assertIn("Und noch mehr dazu.", text)
        self.assertIn("Kommt auch hier vor:\nA · K", text)
        self.assertLessEqual(len(text.encode()), lexikon.MAX_BYTES)

    def test_seite(self):
        ziel = self.ordner / "aus.html"
        with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            verweise.main([str(self.ordner), "--verfahren", "woerter", "--ausgabe", str(ziel)])
        text = ziel.read_text(encoding="utf-8")
        self.assertIn("Buch 1", text)
        self.assertIn("nützlich", text)
        self.assertNotIn("<x>", text)
        self.assertIn("Ingress", text)


if __name__ == "__main__":
    unittest.main()
