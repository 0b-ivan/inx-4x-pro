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

STELLEN = 8
STELLEN_JE_BUCH = 3
MAX_BYTES = 60_000  # Der Reader liest höchstens 64 KB je Eintrag.
NAME = "buecherwissen"


def ort(p, buecher):
    return f"{buecher[p['buch']]} · {p['kopf'] or 'Kapitel %d' % p['kapitel']}"


def fortsetzung(passagen, i):
    """Die folgende Passage desselben Abschnitts, sonst nichts."""
    p, n = passagen[i], passagen[i + 1] if i + 1 < len(passagen) else None
    if n and all(n[k] == p[k] for k in ("buch", "kapitel", "kopf")):
        return n["text"]
    return ""


def artikeltext(begriff, passagen, buecher, rang, fundstellen, stellen):
    """Erklärung mit Fortsetzung, weitere Stellen und am Ende alle Fundorte."""
    je_buch, teile = collections.Counter(), []
    for i in rang:
        p = passagen[i]
        if je_buch[p["buch"]] >= STELLEN_JE_BUCH:
            continue
        je_buch[p["buch"]] += 1
        text = p["text"]
        if not teile and fortsetzung(passagen, i):
            text += "\n\n" + fortsetzung(passagen, i)
        teile.append(f"[{ort(p, buecher)}]\n{text}")
        if len(teile) == stellen:
            break
    orte = dict.fromkeys(ort(passagen[i], buecher) for i in sorted(fundstellen))
    teile.append(f"Kommt auch hier vor:\n" + "\n".join(orte))
    ganz = "\n\n".join(teile)
    return ganz.encode()[:MAX_BYTES].decode(errors="ignore")


def eintraege(passagen, buecher, begriffe, suchen, stellen=STELLEN):
    """Je Begriff ein Artikel aus den am besten erklärenden Stellen, die ihn enthalten."""
    fundstellen = collections.defaultdict(list)
    for i, p in enumerate(passagen):
        for wort in {m.group(0).lower() for m in verweise.WORT.finditer(p["text"])}:
            fundstellen[wort].append(i)
    for begriff in begriffe:
        passend = fundstellen.get(begriff.lower())
        if passend:
            rang = suchen(f"was ist {begriff}?", passend)
            yield begriff, artikeltext(begriff, passagen, buecher, rang, passend, stellen)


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
    ap.add_argument("--stellen", type=int, default=STELLEN, help="ausführliche Stellen je Begriff")
    ap.add_argument("--ausgabe", type=Path, default=Path(NAME))
    ap.add_argument("--zwischenspeicher", type=Path, default=Path(__file__).parent / ".vektoren")
    args = ap.parse_args(argv)
    buecher, passagen = register.einlesen(args.ordner)
    if not passagen:
        raise SystemExit("Kein lesbares EPUB gefunden.")
    begriffe = [b for _, b, _ in verweise.begriffe(passagen, buecher, args.begriffe, zentrale=True)]
    suchen = modell_suche(passagen, args.zwischenspeicher)
    anzahl = schreiben(args.ausgabe, eintraege(passagen, buecher, begriffe, suchen, args.stellen))
    print(f"Fertig: {anzahl} Einträge in {args.ausgabe.resolve()}")


if __name__ == "__main__":
    main()
