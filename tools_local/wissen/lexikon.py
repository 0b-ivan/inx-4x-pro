#!/usr/bin/env python3
"""Prototyp: Lexikon aus den eigenen Büchern im StarDict-Format für den Reader.

    ./start.sh lexikon <Ordner mit EPUBs>

Je Begriff stehen die am besten erklärenden Stellen mit Quelle darin. Den
erzeugten Ordner auf die SD-Karte nach /dictionaries/ kopieren.
"""

import argparse
import collections
import struct
from pathlib import Path

import register
import suche
import verweise

STELLEN = 3
NAME = "buecherwissen"


def eintraege(passagen, buecher, begriffe, suchen):
    """Je Begriff ein Text aus den besten Stellen, die ihn enthalten, höchstens eine je Buch."""
    fundstellen = collections.defaultdict(list)
    for i, p in enumerate(passagen):
        for wort in {m.group(0).lower() for m in verweise.WORT.finditer(p["text"])}:
            fundstellen[wort].append(i)
    for begriff in begriffe:
        passend = fundstellen.get(begriff.lower(), [])
        gesehen, teile = set(), []
        for i in suchen(f"was ist {begriff}?", passend):
            p = passagen[i]
            if p["buch"] in gesehen:
                continue
            gesehen.add(p["buch"])
            teile.append(f"[{buecher[p['buch']]} · {p['kopf'] or 'Kapitel %d' % p['kapitel']}]\n{p['text']}")
            if len(teile) == STELLEN:
                break
        if teile:
            yield begriff, "\n\n".join(teile)


def schreiben(ziel, artikel):
    """Schreibt .ifo, .idx und .dict. Die Reihenfolge ist die von StarDict verlangte."""
    ziel.mkdir(parents=True, exist_ok=True)
    # Erst nach ASCII-Kleinschreibung, dann nach Bytes: so sucht der Reader.
    artikel = sorted(artikel, key=lambda a: (a[0].encode().lower(), a[0].encode()))
    idx, dikt = bytearray(), bytearray()
    for wort, text in artikel:
        daten = text.encode()
        idx += wort.encode() + b"\0" + struct.pack(">II", len(dikt), len(daten))
        dikt += daten
    (ziel / f"{NAME}.idx").write_bytes(idx)
    (ziel / f"{NAME}.dict").write_bytes(dikt)
    (ziel / f"{NAME}.ifo").write_text(
        "StarDict's dict ifo file\nversion=2.4.2\n"
        f"wordcount={len(artikel)}\nidxfilesize={len(idx)}\nbookname=Bücherwissen\nsametypesequence=m\n",
        encoding="utf-8",
    )
    return len(artikel)


def modell_suche(passagen, zwischenspeicher):
    """Rangfolge nach Bedeutung, beschränkt auf die Passagen, die den Begriff enthalten."""
    return suche.modell_suche(passagen, zwischenspeicher, anzahl=len(passagen))


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("ordner", type=Path)
    ap.add_argument("--begriffe", type=int, default=20000)
    ap.add_argument("--ausgabe", type=Path, default=Path(NAME))
    ap.add_argument("--zwischenspeicher", type=Path, default=Path(__file__).parent / ".vektoren")
    args = ap.parse_args(argv)
    buecher, passagen = register.einlesen(args.ordner)
    if not passagen:
        raise SystemExit("Kein lesbares EPUB gefunden.")
    begriffe = [b for _, b, _ in verweise.begriffe(passagen, buecher, args.begriffe, zentrale=True)]
    suchen = modell_suche(passagen, args.zwischenspeicher)
    anzahl = schreiben(args.ausgabe, eintraege(passagen, buecher, begriffe, suchen))
    print(f"Fertig: {anzahl} Einträge in {args.ausgabe.resolve()}")


if __name__ == "__main__":
    main()
