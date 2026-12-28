#!/usr/bin/env python3
"""Repariert EPUBs, die Kavita nicht lesen kann.

    python3 reparieren.py probelauf /books --liste liste.txt --bericht bericht.csv
    python3 reparieren.py schreiben /books --liste liste.txt --sicherung /backup --bericht bericht.csv
    python3 pflege.py     zurueck   /books --sicherung /backup

liste.txt nennt je Zeile ein EPUB, relativ zur Bibliothek. Bearbeitet wird nur, was
dort steht. Ist eine Datei danach immer noch fehlerhaft, bleibt sie unverändert.
"""

import argparse
import csv
import os
import posixpath
import re
import shutil
import sys
import tempfile
import xml.etree.ElementTree as ET
import zipfile
from html import escape
from html.entities import name2codepoint
from pathlib import Path
from urllib.parse import unquote

NCX_TYP = "application/x-dtbncx+xml"
ITEM = re.compile(r"<(?:[\w-]+:)?item\b[^>]*?(?:/>|>\s*</(?:[\w-]+:)?item>)")
ATTRIBUT = re.compile(r"""([\w:-]+)\s*=\s*("[^"]*"|'[^']*')""")


def attribute(element):
    return {k: v[1:-1] for k, v in ATTRIBUT.findall(element)}


def lesen(roh):
    kopf = re.match(rb"""\s*<\?xml[^>]*?encoding=["']([\w-]+)""", roh)
    for kodierung in ([kopf.group(1).decode()] if kopf else []) + ["utf-8-sig", "cp1252"]:
        try:
            text = roh.decode(kodierung)
            break
        except (UnicodeDecodeError, LookupError):
            continue
    else:
        text = roh.decode("utf-8", "replace")
    # Zurückgeschrieben wird immer UTF-8.
    return re.sub(r"""^(\ufeff?\s*<\?xml[^>]*?encoding=["'])[\w-]+""", r"\g<1>utf-8", text.lstrip("\ufeff"))


def gueltig(text):
    try:
        ET.fromstring(text.encode("utf-8"))
        return True
    except ET.ParseError:
        return False


def xml_saeubern(text, taten):
    """Häufige Gründe, aus denen Kavita eine OPF oder NCX nicht lesen kann."""
    # XML 1.1 kann der Leser in Kavita nicht.
    text, n = re.subn(r"""^(\s*<\?xml\s+version\s*=\s*["'])1\.1(["'])""", r"\g<1>1.0\2", text)
    if n:
        taten.append("XML 1.1 auf 1.0")
    if gueltig(text):
        return text

    def entitaet(m):
        name = m.group(1)
        if name in ("amp", "lt", "gt", "quot", "apos") or name not in name2codepoint:
            return m.group(0)
        return f"&#{name2codepoint[name]};"

    neu = re.sub(r"[\x00-\x08\x0b\x0c\x0e-\x1f]", "", text)
    neu = re.sub(r"&(\w+);", entitaet, neu)
    neu = re.sub(r"&(?!(?:\w+|#\d+|#x[0-9a-fA-F]+);)", "&amp;", neu)
    neu = re.sub(r"</([\w:-]+)\s*/>", r"</\1>", neu)
    if re.search(r"\sopf:[\w-]+=", neu) and "xmlns:opf=" not in neu:
        neu = re.sub(r"<((?:[\w-]+:)?package)\b", r'<\1 xmlns:opf="http://www.idpf.org/2007/opf"', neu, count=1)
    if neu != text:
        taten.append("XML gesäubert")
    return neu


def titel_aus_pfad(rel):
    titel = (rel.parent.name or rel.stem).replace("_", " ").strip()
    vorn, trenner, rest = titel.partition(" - ")
    autor = rel.parts[0] if len(rel.parts) > 2 else ""
    if trenner and autor and set(re.findall(r"\w+", vorn.lower())) <= set(re.findall(r"\w+", autor.lower())):
        titel = rest.strip()
    return titel or rel.stem.strip()


def titel_setzen(opf, titel, taten):
    wert = escape(titel, quote=False)
    muster = re.compile(r"<dc:title\b([^>]*?)(?:/>|>(.*?)</dc:title>)", re.S)
    treffer = list(muster.finditer(opf))
    if any((t.group(2) or "").strip() for t in treffer):
        return opf
    if treffer:
        t = treffer[0]
        opf = opf[: t.start()] + f"<dc:title{t.group(1)}>{wert}</dc:title>" + opf[t.end() :]
    else:
        ende = re.search(r"</(?:[\w-]+:)?metadata>", opf)
        if not ende:
            return opf
        ns = "" if "xmlns:dc=" in opf else ' xmlns:dc="http://purl.org/dc/elements/1.1/"'
        opf = opf[: ende.start()] + f"<dc:title{ns}>{wert}</dc:title>" + opf[ende.start() :]
    taten.append(f"Titel gesetzt: {titel}")
    return opf


def manifest_entdoppeln(opf, taten):
    """Doppelte href werden zu einem Eintrag, doppelte id bekommen eine eigene."""
    benutzt = set(re.findall(r"""\bidref\s*=\s*["']([^"']*)""", opf))
    eintraege = [(m, attribute(m.group(0))) for m in ITEM.finditer(opf)]
    ids = {a.get("id") for _, a in eintraege}
    je_href, weg, umleiten = {}, [], {}
    for m, a in eintraege:
        href = a.get("href")
        if href is None:
            weg.append(m)
            continue
        alt = je_href.get(href)
        if alt is None:
            je_href[href] = (m, a)
            continue
        # Behalten wird der Eintrag, auf den das Inhaltsverzeichnis des Buchs zeigt.
        behalten, raus = (alt, (m, a))
        if a.get("id") in benutzt and alt[1].get("id") not in benutzt:
            behalten, raus = (m, a), alt
        je_href[href] = behalten
        weg.append(raus[0])
        if raus[1].get("id") != behalten[1].get("id"):
            umleiten[raus[1].get("id")] = behalten[1].get("id")
    gesehen, umbenennen = set(), {}
    for m, a in eintraege:
        if m in weg:
            continue
        kennung = a.get("id")
        if kennung in gesehen:
            n = 2
            while f"{kennung}_{n}" in ids:
                n += 1
            ids.add(f"{kennung}_{n}")
            umbenennen[m.start()] = f"{kennung}_{n}"
        gesehen.add(kennung)
    if not weg and not umbenennen:
        return opf
    aenderungen = [(m.start(), m.end(), "") for m in weg]
    for m, _ in eintraege:
        if m.start() in umbenennen:
            neu = re.sub(r"""(\sid\s*=\s*["'])[^"']*""", lambda t: t.group(1) + umbenennen[m.start()], m.group(0), count=1)
            aenderungen.append((m.start(), m.end(), neu))
    for anfang, ende, neu in sorted(aenderungen, reverse=True):
        opf = opf[:anfang] + neu + opf[ende:]
    for alt, neu in umleiten.items():
        opf = re.sub(rf"""(\b(?:idref|toc|content)\s*=\s*["']){re.escape(alt)}(["'])""", rf"\g<1>{neu}\2", opf)
    taten.append(f"Manifest: {len(weg)} Einträge entfernt, {len(umbenennen)} id umbenannt")
    return opf


def ncx_ergaenzen(ncx, erste_seite, titel, taten):
    nummer = 0

    def kennung(m):
        nonlocal nummer
        nummer += 1
        return f'{m.group(0)} id="nav_reparatur_{nummer}"'

    ncx = re.sub(r"<(?:[\w-]+:)?navPoint\b(?![^>]*\sid\s*=)", kennung, ncx)
    if nummer:
        taten.append(f"{nummer} Sprungmarken mit id versehen")
    wurzel = re.search(r"<((?:[\w-]+:)?)ncx\b[^>]*?>", ncx)
    if not wurzel:
        return ncx
    p = wurzel.group(1)
    fehlt = [n for n in ("head", "docTitle", "navMap") if not re.search(rf"<{p}{n}\b", ncx)]
    if "head" in fehlt:
        ncx = ncx[: wurzel.end()] + f"<{p}head></{p}head>" + ncx[wurzel.end() :]
    zusatz = ""
    if "docTitle" in fehlt:
        zusatz += f"<{p}docTitle><{p}text>{escape(titel)}</{p}text></{p}docTitle>"
    if "navMap" in fehlt and erste_seite:
        zusatz += (
            f'<{p}navMap><{p}navPoint id="start" playOrder="1"><{p}navLabel><{p}text>Start</{p}text></{p}navLabel>'
            f'<{p}content src="{escape(erste_seite)}"/></{p}navPoint></{p}navMap>'
        )
    if zusatz:
        nach = re.search(rf"</{p}head>|<{p}head\s*/>", ncx)
        ncx = ncx[: nach.end()] + zusatz + ncx[nach.end() :]
    if fehlt:
        taten.append("Inhaltsverzeichnis ergänzt: " + ", ".join(fehlt))
    return ncx


def reparieren(pfad, rel):
    """(neue Dateien im Archiv, Taten, Grund falls nicht reparierbar)."""
    with zipfile.ZipFile(pfad) as z:
        namen = set(z.namelist())
        if "META-INF/encryption.xml" in namen:
            return {}, [], "verschlüsselt"
        container = ET.fromstring(z.read("META-INF/container.xml"))
        opf_name = container.find(".//{*}rootfile").get("full-path")
        taten, neu = [], {}
        alt = lesen(z.read(opf_name))
        opf = xml_saeubern(alt, taten)
        version = re.compile(r"""(<(?:[\w-]+:)?package\b[^>]*?\sversion\s*=\s*["'])1\.[01](["'])""")
        if version.search(opf):
            opf = version.sub(r"\g<1>2.0\2", opf)
            taten.append("Version 1.x auf 2.0")
        opf = manifest_entdoppeln(opf, taten)
        titel = titel_aus_pfad(rel)
        opf = titel_setzen(opf, titel, taten)
        if not gueltig(opf):
            return {}, taten, "OPF bleibt ungültiges XML"
        baum = ET.fromstring(opf.encode("utf-8"))
        items = {i.get("id"): i for i in baum.iterfind(".//{*}manifest/{*}item")}
        spine = baum.find(".//{*}spine")
        toc = spine.get("toc") if spine is not None else None
        if toc and toc not in items:
            ncx_id = next((k for k, i in items.items() if i.get("media-type") == NCX_TYP), None)
            ersatz = f' toc="{ncx_id}"' if ncx_id else ""
            opf = re.sub(r"""\stoc\s*=\s*["'][^"']*["']""", lambda _: ersatz, opf, count=1)
            toc = ncx_id
            taten.append("Verweis auf das Inhaltsverzeichnis berichtigt")
        if opf != alt:
            neu[opf_name] = opf.encode("utf-8")
        if toc in items:
            basis = posixpath.dirname(opf_name)
            ncx_name = posixpath.normpath(posixpath.join(basis, unquote(items[toc].get("href", ""))))
            if ncx_name not in namen:
                return {}, taten, "Inhaltsverzeichnis fehlt im Archiv"
            alt_ncx = lesen(z.read(ncx_name))
            ncx = xml_saeubern(alt_ncx, taten)
            erste = next((items[r.get("idref")].get("href") for r in spine if r.get("idref") in items), None)
            if erste:
                erste = posixpath.relpath(
                    posixpath.join(basis, erste), posixpath.dirname(ncx_name) or "."
                )
            ncx = ncx_ergaenzen(ncx, erste, titel, taten)
            if not gueltig(ncx):
                return {}, taten, "Inhaltsverzeichnis bleibt ungültiges XML"
            if ncx != alt_ncx:
                neu[ncx_name] = ncx.encode("utf-8")
    return neu, taten, ""


def schreiben(pfad, neu_dateien, sicherung):
    sicherung.parent.mkdir(parents=True, exist_ok=True)
    # Eine vorhandene Sicherung ist das Original und wird nie überschrieben.
    if not sicherung.exists():
        teil = sicherung.with_name(sicherung.name + ".teil")
        shutil.copy2(pfad, teil)
        os.replace(teil, sicherung)
    fd, neu = tempfile.mkstemp(dir=pfad.parent, suffix=".tmp")
    os.close(fd)
    try:
        with zipfile.ZipFile(pfad) as alt, zipfile.ZipFile(neu, "w") as z:
            for info in alt.infolist():
                z.writestr(info, neu_dateien.get(info.filename) or alt.read(info))
        with zipfile.ZipFile(neu) as z:
            if z.testzip():
                raise zipfile.BadZipFile("Prüfsumme der neuen Datei stimmt nicht")
        stat = pfad.stat()
        os.chmod(neu, stat.st_mode)
        try:
            os.chown(neu, stat.st_uid, stat.st_gid)
        except (AttributeError, PermissionError):
            pass
        os.replace(neu, pfad)
    finally:
        if os.path.exists(neu):
            os.remove(neu)


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("befehl", choices=["probelauf", "schreiben"])
    p.add_argument("bibliothek", type=Path)
    p.add_argument("--liste", type=Path, required=True, help="je Zeile ein EPUB, relativ zur Bibliothek")
    p.add_argument("--sicherung", type=Path, help="Ordner außerhalb der Bibliothek für die Originale")
    p.add_argument("--bericht", type=Path, default=Path("reparatur.csv"))
    args = p.parse_args(argv)
    wurzel = args.bibliothek.resolve()
    echt = args.befehl == "schreiben"
    if echt:
        if not args.sicherung:
            p.error("--sicherung fehlt")
        ziel = args.sicherung.resolve()
        if ziel == wurzel or wurzel in ziel.parents:
            sys.exit("Die Sicherung darf nicht in der Bibliothek liegen (Kavita würde sie einlesen).")
    # Nicht strip(): Dateinamen dürfen vor ".epub" ein Leerzeichen haben.
    eintraege = [z.rstrip("\r\n") for z in args.liste.read_text(encoding="utf-8").splitlines() if z.strip()]
    repariert = 0
    with open(args.bericht, "w", newline="", encoding="utf-8-sig") as f:
        bericht = csv.writer(f, delimiter=";")
        bericht.writerow(["Datei", "Ergebnis", "Änderungen"])
        for eintrag in eintraege:
            pfad = (wurzel / eintrag).resolve()
            try:
                rel = pfad.relative_to(wurzel)
                neu, taten, grund = reparieren(pfad, rel)
                if not grund and neu and echt:
                    schreiben(pfad, neu, args.sicherung / rel)
            except Exception as e:  # ein kaputtes Buch darf den Lauf nicht abbrechen
                neu, taten, grund = {}, [], f"{type(e).__name__}: {e}"
            ergebnis = f"nicht repariert: {grund}" if grund else "repariert" if neu else "nichts zu tun"
            repariert += ergebnis == "repariert"
            bericht.writerow([eintrag, ergebnis, "; ".join(taten)])
    print(f"{len(eintraege)} Bücher, {repariert} repariert, {'geschrieben' if echt else 'Probelauf, nichts geändert'}")
    print(f"Bericht: {args.bericht}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
