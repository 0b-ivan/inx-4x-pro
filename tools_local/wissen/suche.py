#!/usr/bin/env python3
"""Prototyp: Bedeutungssuche über alle Bücher als kleines lokales Programm.

    ./start.sh suche <Ordner mit EPUBs>

Öffnet nichts nach außen: Der Dienst hört nur auf 127.0.0.1.
"""

import argparse
import hashlib
import json
import re
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlsplit

import register
import verweise

# Zuschläge auf die Kosinus-Ähnlichkeit. e5-Werte liegen dicht, kleine Beträge wirken.
STICHWORT = 0.04
ERKLAERUNG = 0.04


def fachwoerter(frage):
    alle = [w for w in re.split(r"[^\w/+-]+", frage.lower()) if len(w) > 1]
    return [w for w in alle if w not in verweise.STOPP] or alle


def muster(wort):
    return rf"(?<!\w){re.escape(wort)}(?!\w)"


def zuschlag(frage, text):
    woerter = fachwoerter(frage)
    if not woerter:
        return 0.0
    klein = text.lower()
    gefunden = [w for w in woerter if re.search(muster(w), klein)]
    wert = STICHWORT * len(gefunden) / len(woerter)
    if re.match(r"\s*(was (ist|sind|bedeutet|heißt)|what (is|are)) ", frage, re.I):
        for w in gefunden:
            # "X ist ein …", "X steht für …", "Langform (X)"
            if re.search(muster(w) + r"(?: \([^)]*\))? (?:ist|sind) (?:ein|eine|der|die|das)\b", klein) or re.search(
                muster(w) + r"(?: \([^)]*\))? (?:steht für|bezeichnet|bedeutet)\b|\(" + re.escape(w) + r"\)", klein
            ):
                return wert + ERKLAERUNG
    return wert


def rangfolge(frage, passagen, aehnlich, anzahl=10, kandidaten=None):
    auswahl = range(len(passagen)) if kandidaten is None else kandidaten
    werte = [(float(aehnlich[i]) + zuschlag(frage, passagen[i]["text"]), i) for i in auswahl]
    return [i for _, i in sorted(werte, reverse=True)[:anzahl]]


SEITE = """<!doctype html><html lang="de"><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>Bücher fragen</title>
<style>body{font:16px/1.5 system-ui;max-width:52rem;margin:2rem auto;padding:0 1rem}
input{font:inherit;width:100%;box-sizing:border-box;padding:.5rem}article{border-top:1px solid #ccc;padding:.5rem 0}
small{color:#666}</style>
<h1>Bücher fragen</h1><form><input id="q" type="search" placeholder="Frage eingeben und Enter drücken" autofocus></form>
<div id="treffer"></div><script>
const ziel=document.getElementById('treffer');
function el(tag,text){const e=document.createElement(tag);e.textContent=text;return e}
document.querySelector('form').onsubmit=async e=>{e.preventDefault();ziel.replaceChildren(el('p','Suche …'));
 const r=await fetch('/q?s='+encodeURIComponent(document.getElementById('q').value));
 ziel.replaceChildren(...(await r.json()).map(t=>{const a=el('article','');a.append(el('small',t.ort),el('p',t.text));return a}))}
</script></html>"""


def behandler(passagen, buecher, suchen, port):
    erlaubt = {f"127.0.0.1:{port}", f"localhost:{port}"}

    class Behandler(BaseHTTPRequestHandler):
        def do_GET(self):
            # Fremde Webseiten sollen den Buchtext nicht über einen umgebogenen Namen lesen können.
            if self.headers.get("Host") not in erlaubt:
                self.send_error(403)
                return
            url = urlsplit(self.path)
            if url.path == "/":
                self.antwort("text/html", SEITE)
            elif url.path == "/q":
                frage = parse_qs(url.query).get("s", [""])[0][:300]
                treffer = []
                for i in suchen(frage) if frage.strip() else []:
                    p = passagen[i]
                    ort = f"{buecher[p['buch']]} · {p['kopf'] or 'Kapitel %d' % p['kapitel']} · Absatz {p['absatz']}"
                    treffer.append({"ort": ort, "text": p["text"]})
                self.antwort("application/json", json.dumps(treffer, ensure_ascii=False))
            else:
                self.send_error(404)

        def antwort(self, art, inhalt):
            daten = inhalt.encode()
            self.send_response(200)
            self.send_header("Content-Type", f"{art}; charset=utf-8")
            self.send_header("Content-Length", str(len(daten)))
            self.end_headers()
            self.wfile.write(daten)

        def log_message(self, *args):
            pass

    return Behandler


def modell_suche(passagen, zwischenspeicher, anzahl=10):
    import numpy as np
    from sentence_transformers import SentenceTransformer

    modell = SentenceTransformer(verweise.MODELL)
    stand = hashlib.sha256("\0".join([verweise.MODELL] + [p["text"] for p in passagen]).encode()).hexdigest()[:16]
    datei = zwischenspeicher / f"vektoren-{stand}.npy"
    if datei.exists():
        vektoren = np.load(datei)
    else:
        vektoren = modell.encode(
            ["passage: " + p["text"] for p in passagen], normalize_embeddings=True, show_progress_bar=True
        ).astype(np.float32)
        zwischenspeicher.mkdir(parents=True, exist_ok=True)
        np.save(datei, vektoren)

    def suchen(frage, kandidaten=None):
        q = modell.encode(["query: " + frage], normalize_embeddings=True)[0]
        return rangfolge(frage, passagen, vektoren @ q, anzahl, kandidaten)

    return suchen


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("ordner", type=Path)
    ap.add_argument("--port", type=int, default=8765)
    ap.add_argument("--zwischenspeicher", type=Path, default=Path(__file__).parent / ".vektoren")
    args = ap.parse_args(argv)
    buecher, passagen = register.einlesen(args.ordner)
    if not passagen:
        raise SystemExit("Kein lesbares EPUB gefunden.")
    suchen = modell_suche(passagen, args.zwischenspeicher)
    server = ThreadingHTTPServer(("127.0.0.1", args.port), behandler(passagen, buecher, suchen, args.port))
    print(f"Suche läuft: http://127.0.0.1:{args.port}/ (Ende mit Strg+C)", flush=True)
    server.serve_forever()


if __name__ == "__main__":
    main()
