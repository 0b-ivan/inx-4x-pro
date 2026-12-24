"""python3 -m unittest discover -s tools_local/woerterbuch"""

import gzip
import json
import struct
import tempfile
import unittest
import zlib
from pathlib import Path

import build


class BuildTest(unittest.TestCase):
    def test_dictzip_bloecke_lassen_sich_einzeln_lesen(self):
        data = bytes(range(256)) * 700  # mehr als drei Blöcke
        packed = build.dictzip(data)
        self.assertEqual(gzip.decompress(packed), data)

        xlen = struct.unpack_from("<H", packed, 10)[0]
        self.assertEqual(packed[12:14], b"RA")
        _, chunk, count = struct.unpack_from("<HHH", packed, 16)
        sizes = struct.unpack_from(f"<{count}H", packed, 22)
        start = 12 + xlen + sum(sizes[:2])
        third = zlib.decompressobj(-15).decompress(packed[start : start + sizes[2]])
        self.assertEqual(third, data[2 * chunk : 3 * chunk])

    def test_sprungtabelle_wie_am_geraet(self):
        source = b"".join(f"w{i:04d}".encode() + b"\0" + bytes(8) for i in range(600))
        table = build.sidecar(b"QIDX", source, 8)
        self.assertEqual(table[:4], b"QIDX")
        self.assertEqual(struct.unpack_from("<5I", table, 4), (2, 256, 3, len(source), 600))
        # Eintrag 256 und 512: je 14 Bytes pro Eintrag.
        self.assertEqual(struct.unpack_from("<3I", table, 24), (0, 256 * 14, 512 * 14))

    def test_lautschrift_faellt_weg(self):
        self.assertEqual(build.strip_pronunciation("Haus /haʊs/ <n>\nhouse"), "Haus <n>\nhouse")
        self.assertEqual(build.strip_pronunciation("Haus /haʊs/\nhouse"), "Haus\nhouse")
        self.assertEqual(build.strip_pronunciation("km\n/h/ bleibt"), "km\n/h/ bleibt")

    def test_cirrus_nimmt_die_meistgelesenen_erreichbaren(self):
        def doc(title, score, redirects=()):
            return {
                "title": title,
                "namespace": 0,
                "opening_text": f"Über {title}.",
                "popularity_score": score,
                "redirect": [{"namespace": 0, "title": r} for r in redirects],
            }

        docs = [
            doc("Selten", 0.1),
            doc("Angela Merkel", 0.9, ["Merkel", "Angela D. Merkel"]),
            doc("Ohne Zugang", 1.0),
            doc("Haus", 0.5),
        ]
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / "dump.json"
            source.write_text(
                "".join('{"index":{}}\n' + json.dumps(d) + "\n" for d in docs), encoding="utf-8"
            )
            entries, forms = build.read_cirrus(str(source), limit=2)
        self.assertEqual(sorted(entries), ["Angela Merkel", "Haus"])
        self.assertEqual(forms, {"Merkel": {"Angela Merkel"}})

    def test_cirrus_klammertitel_und_mehrdeutiges(self):
        def doc(title, score, categories=(), redirects=(), text=None):
            return {
                "title": title,
                "namespace": 0,
                "opening_text": text or f"Über {title}.",
                "popularity_score": score,
                "category": list(categories),
                "redirect": [{"namespace": 0, "title": r} for r in redirects],
            }

        docs = [
            doc("Python", 0.9, ["Begriffsklärung"], text="Python steht für:"),
            doc("Python (Mythologie)", 0.8),
            doc("Python (Programmiersprache)", 0.3, ["Objektorientierte Programmiersprache"]),
            doc("Docker (Software)", 0.01, ["Virtualisierungssoftware"]),
            doc("Franz Kafka", 0.7, redirects=["Kafka"]),
            doc("Apache Kafka", 0.02, ["Freie Software"]),
            doc("Domain Name System", 0.5, redirects=["Domänennamensystem", "DNS"]),
            doc("SWIFT", 0.6),
            doc("Swift (Programmiersprache)", 0.02, ["Programmiersprache"]),
        ]
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / "dump.json"
            source.write_text(
                "".join('{"index":{}}\n' + json.dumps(d) + "\n" for d in docs), encoding="utf-8"
            )
            # Nur 5 nach Beliebtheit: die Technikartikel kommen trotzdem mit.
            entries, forms = build.read_cirrus(str(source), limit=5)
        self.assertTrue(entries["Python"].startswith("Python (Programmiersprache)\n"))
        self.assertIn("Python (Mythologie)", entries["Python"])
        self.assertEqual(forms["Docker"], {"Docker (Software)"})
        self.assertTrue(entries["Kafka"].startswith("Apache Kafka\n"))
        self.assertIn("Franz Kafka", entries["Kafka"])
        self.assertEqual(forms["DNS"], {"Domain Name System"})
        # Ein Eintrag für „Swift“ und „SWIFT“, die Technik zuerst.
        self.assertTrue(entries["SWIFT"].startswith("Swift (Programmiersprache)\n"))
        self.assertIn("\n\nSWIFT\n", entries["SWIFT"])
        self.assertEqual(build.probe(["python", "docker", "dns", "Terraform"], entries, forms), ["Terraform"])

    def test_abkuerzungen_aus_der_einleitung(self):
        self.assertEqual(build.abbreviations("Secure Shell oder SSH bezeichnet ein Protokoll."), ["SSH"])
        self.assertEqual(build.abbreviations("Das Domain Name System, deutsch Domain-Namen-System, (DNS) ist"), ["DNS"])
        self.assertEqual(build.abbreviations("Eine Schnittstelle (englisch interface, kurz API) ist"), ["API"])
        self.assertEqual(build.abbreviations("Transport Layer Security (TLS, deutsch X) ist"), ["TLS"])
        self.assertEqual(build.clean_intro("Git [] ist. Python ([], []) auch."), "Git ist. Python auch.")
        docs = [
            {
                "title": "Secure Shell",
                "namespace": 0,
                "opening_text": "Secure Shell oder SSH bezeichnet ein Netzwerkprotokoll.",
                "popularity_score": 0.1,
                "category": ["Netzwerkprotokoll"],
            }
        ]
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / "dump.json"
            source.write_text("".join('{"index":{}}\n' + json.dumps(d) + "\n" for d in docs), encoding="utf-8")
            entries, forms = build.read_cirrus(str(source))
        self.assertEqual(build.probe(["ssh"], entries, forms), [])

    def test_herkunft_und_fremde_schrift_fallen_weg(self):
        intro = "Ein Phänomen (bildungssprachlich auch Phänomenon, Plural Phänomene; von altgriechisch x) ist etwas."
        self.assertEqual(build.drop_etymology(intro), "Ein Phänomen ist etwas.")
        kurz = "Das Domain Name System (DNS) ist ein System."
        self.assertEqual(build.drop_etymology(kurz), kurz)
        self.assertEqual(build.clean_intro("von φαινόμενον phainomenon, Kreiszahl π"), "von phainomenon, Kreiszahl π")

    def test_passende_abkuerzung_steht_vorn(self):
        def doc(title, score, text):
            return {"title": title, "namespace": 0, "opening_text": text, "popularity_score": score,
                    "category": ["Netzwerkprotokoll"]}

        docs = [
            doc("Let’s Encrypt", 0.9, "Let’s Encrypt stellt Zertifikate aus (TLS)."),
            doc("Transport Layer Security", 0.1, "Transport Layer Security (TLS) ist ein Protokoll."),
        ]
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / "dump.json"
            source.write_text("".join('{"index":{}}\n' + json.dumps(d) + "\n" for d in docs), encoding="utf-8")
            entries, _ = build.read_cirrus(str(source))
        self.assertTrue(entries["TLS"].startswith("Transport Layer Security\n"))

    def test_computing_ist_ueber_das_erste_wort_erreichbar(self):
        self.assertEqual(build.title_key("Cloud Computing"), "Cloud")

    def test_kuerzen_am_satzende(self):
        self.assertEqual(build.shorten("Erster Satz. Zweiter Satz.", 20), "Erster Satz.")

    def test_wiktextract_mit_gebeugten_formen(self):
        lines = [
            {
                "word": "Haus",
                "lang_code": "de",
                "pos_title": "Substantiv",
                "senses": [{"glosses": ["Gebäude zum Wohnen"]}],
                "forms": [{"form": "Häuser"}, {"form": "des Hauses"}],
            },
            {"word": "ging", "lang_code": "de", "senses": [{"form_of": [{"word": "gehen"}]}]},
            {"word": "gehen", "lang_code": "de", "senses": [{"glosses": ["sich zu Fuß bewegen"]}]},
            {"word": "house", "lang_code": "en", "senses": [{"glosses": ["x"]}]},
        ]
        with tempfile.TemporaryDirectory() as folder:
            source = Path(folder) / "raw.jsonl"
            source.write_text("".join(json.dumps(line) + "\n" for line in lines), encoding="utf-8")
            entries, forms = build.read_wiktextract(str(source))
            self.assertEqual(sorted(entries), ["Haus", "gehen"])
            out = Path(folder) / "out"
            out.mkdir()
            build.write_stardict(out, "de-wiktionary", "t", "q", entries, forms)

            words = [word for word in (out / "de-wiktionary.idx").read_bytes().split(b"\0") if word]
            self.assertTrue(words[0].startswith(b"gehen"))  # ohne Groß/Klein: gehen vor Haus
            syn = (out / "de-wiktionary.syn").read_bytes()
            self.assertEqual(syn, b"ging\0\0\0\0\0" + "Häuser".encode() + b"\0\0\0\0\x01")


if __name__ == "__main__":
    unittest.main()
