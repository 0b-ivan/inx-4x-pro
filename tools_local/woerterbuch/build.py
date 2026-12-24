#!/usr/bin/env python3
"""Baut die Wörterbuchpakete für „Wörterbücher laden“ im Gerät.

Aus jeder Quelle wird ein StarDict-Wörterbuch (.ifo, .idx, .dict.dz, ggf. .syn)
samt LIZENZ.txt, dazu ein Katalog dictionaries.json. Alles liegt flach im
Ausgabeordner, so wie es als Anhänge eines Releases gebraucht wird.

  build.py --out dist \\
    --dictd de-en /usr/share/dictd/freedict-deu-eng \\
    --dictd en-de /usr/share/dictd/freedict-eng-deu \\
    --wiktextract de-wiktionary raw-wiktextract-data.jsonl.gz \\
    --cirrus de-wikipedia -          # CirrusSearch-Abzug, hier von stdin

Nur Standardbibliothek.
"""

import argparse
import gzip
import heapq
import json
import re
import struct
import sys
import zlib
from pathlib import Path

CHUNK = 58315  # übliche dictzip-Blockgröße
MAX_CHUNKS = 8192  # Grenze des Lesers in der Firmware
MAX_HEADWORD_BYTES = 255
MAX_NAME = 31
WIKI_ARTICLES = 100_000
WIKI_IT_ARTICLES = 30_000
WIKI_MEANINGS = 4
WIKI_MEANING_CHARS = 700
WIKI_INTRO_CHARS = 2000
WIKI_REDIRECTS = 30
B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"

# Passend zu src/util/Dictionary.{h,cpp}.
SAMPLE_INTERVAL = 256
SIDECAR_VERSION = 2

SOURCES = {
    "de-en": ("Deutsch → Englisch", "GPL", "FreeDict deu-eng, https://freedict.org/, GPL-2.0-or-later"),
    "en-de": ("Englisch → Deutsch", "GPL", "FreeDict eng-deu, https://freedict.org/, GPL-2.0-or-later"),
    "de-wiktionary": (
        "Deutsch (Wiktionary)",
        "CC BY-SA 4.0",
        "Deutschsprachiges Wiktionary, https://de.wiktionary.org/, CC BY-SA 4.0;\n"
        "aufbereitet mit wiktextract, https://kaikki.org/",
    ),
    "de-wikipedia": (
        "Wikipedia (Deutsch, meistgelesen)",
        "CC BY-SA 4.0",
        "Einleitungen aus der deutschsprachigen Wikipedia, https://de.wikipedia.org/, CC BY-SA 4.0;\n"
        "Autoren je Artikel in dessen Versionsgeschichte. Aus dem CirrusSearch-Abzug von Wikimedia.",
    ),
}


def sort_key(word: str):
    """StarDict-Reihenfolge: erst ohne ASCII-Großschreibung, dann byteweise."""
    raw = word.encode("utf-8")
    return (raw.lower(), raw)


def usable_headword(word: str) -> bool:
    return bool(word) and "\0" not in word and len(word.encode("utf-8")) <= MAX_HEADWORD_BYTES


def b64_number(text: str) -> int:
    value = 0
    for char in text:
        value = value * 64 + B64.index(char)
    return value


# FreeDict setzt die Lautschrift als „/…/“ hinter das Stichwort. Den Leseschriften
# fehlen die Lautzeichen, am Gerät stünden dort nur Ersatzzeichen.
PRONUNCIATION = re.compile(r"\A([^\n]*?) /[^\n]*?/(?=[ \n,;<]|\Z)")


def strip_pronunciation(text: str) -> str:
    return PRONUNCIATION.sub(r"\1", text)


def read_dictd(prefix: str):
    """Liest <prefix>.index und <prefix>.dict.dz (dictd, so liefert es apt)."""
    with gzip.open(prefix + ".dict.dz", "rb") as handle:
        data = handle.read()
    entries = {}
    with open(prefix + ".index", encoding="utf-8") as handle:
        for line in handle:
            word, offset, length = line.rstrip("\n").split("\t")[:3]
            if word.startswith(("00database", "00-database")) or not usable_headword(word):
                continue
            start = b64_number(offset)
            text = data[start : start + b64_number(length)].decode("utf-8", "replace").strip()
            text = strip_pronunciation(text)
            if text and text not in entries.setdefault(word, []):
                entries[word].append(text)
    return {word: "\n\n".join(texts) for word, texts in entries.items()}, {}


def read_wiktextract(path: str):
    """Liest die JSONL-Ausgabe von wiktextract (de-Edition), nur deutsche Wörter."""
    texts = {}
    forms = {}  # gebeugte Form -> Grundformen
    opener = gzip.open if path.endswith(".gz") else open
    with opener(path, "rt", encoding="utf-8") as handle:
        for line in handle:
            item = json.loads(line)
            word = item.get("word", "")
            if item.get("lang_code") != "de" or not usable_headword(word):
                continue
            meanings = []
            for sense in item.get("senses", []):
                lemmas = [f.get("word", "") for f in sense.get("form_of", [])]
                if lemmas:
                    for lemma in lemmas:
                        forms.setdefault(word, set()).add(lemma)
                    continue
                gloss = "; ".join(sense.get("glosses", [])).strip()
                if gloss:
                    meanings.append(gloss)
            if not meanings:
                continue
            title = item.get("pos_title") or item.get("pos") or ""
            body = "\n".join(f"{number}. {gloss}" for number, gloss in enumerate(meanings[:20], 1))
            texts.setdefault(word, []).append(f"{title}\n{body}".strip())
            for form in item.get("forms", []):
                inflected = form.get("form", "")
                # Mehrwortformen („des Hauses“) findet die Wortauswahl nie.
                if inflected and " " not in inflected and inflected != word:
                    forms.setdefault(inflected, set()).add(word)
    return {word: "\n\n".join(parts) for word, parts in texts.items()}, forms


def shorten(text: str, limit: int) -> str:
    """Kürzt am letzten Satzende vor der Grenze."""
    if len(text) <= limit:
        return text
    cut = text[:limit]
    end = cut.rfind(". ")
    return cut[: end + 1] if end > limit // 2 else cut.rstrip() + " …"


# Kategorien, an denen ein Technikartikel erkannt wird.
IT_CATEGORY = re.compile(
    r"software|programmier|informatik|netzwerkprotokoll|rechnernetz|internet-protokoll|anwendungsprotokoll|schnittstelle|internetstandard|"
    r"betriebssystem|datenbank|kryptologie|virtualisierung|linux|dateiformat|it-sicherheit|cloud",
    re.IGNORECASE,
)
TITLE_WITH_HINT = re.compile(r"\A(\S+) \([^()]*\)\Z")
# „Apache Kafka“ steht im Text als „Kafka“.
VENDOR_PREFIXES = ("Apache ", "HashiCorp ")
# „Cloud Computing“ steht im Text oft nur als „Cloud“.
TECH_SUFFIXES = (" Computing",)


# „DNS“, „SSH“, „API“ sind in der Wikipedia Begriffsklärungen statt Weiterleitungen.
# Die Abkürzung steht dafür am Anfang des Artikels.
ABBREVIATION = r"([A-Z][A-Z0-9]{1,7})(?![\w-])"
ABBREVIATIONS = (
    re.compile(r"\(" + ABBREVIATION + r"[\s;,)]"),
    re.compile(r"[,;] " + ABBREVIATION + r"\)"),
    re.compile(r"\b(?:kurz|oder|abgekürzt|Abk\.)[:,]? „?" + ABBREVIATION),
)
# Reste entfernter Aussprache: „[]“, „()“, „(deutsche Aussprache: )“.
EMPTY_PRONUNCIATION = (
    (re.compile(r"\s*\[[\s,;]*\]"), ""),
    (re.compile(r"[,;]?\s*(?:(?:deutsche|englische) )?Aussprache:(?=\s*[,;)])"), ""),
    (re.compile(r"\s*\([\s,;:]*\)"), ""),
    (re.compile(r"\(\s*[,;]\s*"), "("),
)


# Schriften, die die Lesefonts nicht zeigen (sonst Ersatzkästchen).
FOREIGN = re.compile(
    "(?:[\u0370-\u03ff\u1f00-\u1fff\u0590-\u08ff\u0900-\u0e7f\u3040-\u30ff\u3400-\u9fff\uac00-\ud7af][\u0300-\u036f]*\\s*){2,}"
)
# Klammern mit Herkunft und Lautung verdrängen die eigentliche Erklärung.
ETYMOLOGY = re.compile(r"griechisch|lateinisch|Plural|Aussprache|Lehnwort|Kunstwort")


def initials(title: str) -> str:
    return "".join(part[0] for part in re.split(r"[\s-]+", title) if part).upper()


def drop_etymology(intro: str) -> str:
    """Entfernt die erste Klammer im ersten Satzteil, wenn sie nur Herkunft erklärt."""
    start = intro.find("(")
    if not 0 < start < 120:
        return intro
    depth = 0
    for end in range(start, len(intro)):
        depth += {"(": 1, ")": -1}.get(intro[end], 0)
        if depth == 0:
            inner = intro[start : end + 1]
            if len(inner) > 40 and ETYMOLOGY.search(inner):
                return intro[:start].rstrip() + intro[end + 1 :]
            break
    return intro


def abbreviations(intro: str) -> list:
    head = intro[:300]
    return sorted({match for pattern in ABBREVIATIONS for match in pattern.findall(head)})


def clean_intro(intro: str) -> str:
    for pattern, replacement in EMPTY_PRONUNCIATION:
        intro = pattern.sub(replacement, intro)
    return FOREIGN.sub("", intro)


def is_disambiguation(item: dict, intro: str) -> bool:
    if any("Begriffsklärung" in c for c in item.get("category") or []):
        return True
    return len(intro) < 200 and intro.endswith(":")


def title_key(title: str) -> str:
    """Das Wort, unter dem ein Titel im Text steht, sonst leer."""
    if " " not in title:
        return title
    match = TITLE_WITH_HINT.match(title)
    if match:
        return match.group(1)
    for prefix in VENDOR_PREFIXES:
        if title.startswith(prefix) and " " not in title[len(prefix) :]:
            return title[len(prefix) :]
    for suffix in TECH_SUFFIXES:
        if title.endswith(suffix) and " " not in title[: -len(suffix)]:
            return title[: -len(suffix)]
    return ""


def push_best(heap: list, record: tuple, limit: int):
    if len(heap) < limit:
        heapq.heappush(heap, record)
    elif limit and record > heap[0]:
        heapq.heapreplace(heap, record)


def read_cirrus(path: str, limit: int = WIKI_ARTICLES, it_limit: int = WIKI_IT_ARTICLES):
    """Die meistgelesenen Artikel aus dem CirrusSearch-Abzug (abwechselnd Kopf- und Dokumentzeile).

    Die Wortauswahl im Gerät sucht einzelne Wörter. Deshalb zählen nur Artikel,
    die über ein Wort erreichbar sind. Technikartikel kommen zusätzlich zu den
    meistgelesenen dazu. Teilen sich mehrere Artikel ein Wort, stehen sie in
    einem gemeinsamen Eintrag, Technik zuerst.
    """
    popular = []  # Min-Heaps: (Beliebtheit, laufende Nummer, Titel, Text, Weiterleitungen, Technik)
    technical = []
    handle = sys.stdin if path == "-" else open(path, encoding="utf-8")
    try:
        for number, line in enumerate(handle):
            item = json.loads(line)
            title = item.get("title", "")
            intro = clean_intro((item.get("opening_text") or "").strip())
            if item.get("namespace") != 0 or not intro or not usable_headword(title):
                continue
            if is_disambiguation(item, intro):
                continue
            score = item.get("popularity_score") or 0.0
            is_it = any(IT_CATEGORY.search(c) for c in item.get("category") or [])
            redirects = [
                r.get("title", "")
                for r in item.get("redirect") or []
                if r.get("namespace") == 0 and " " not in r.get("title", " ") and usable_headword(r.get("title", ""))
            ]
            # Abkürzungen und kurze Namen zuerst („DNS“ vor Schreibvarianten).
            redirects.sort(key=lambda r: (not r.isupper(), len(r), r))
            redirects = redirects[:WIKI_REDIRECTS]
            if is_it:
                redirects += [a for a in abbreviations(intro) if a not in redirects and a != title]
            if not title_key(title) and not redirects:
                continue
            # Abkürzungen stehen oft in der Herkunftsklammer, deshalb erst danach kürzen.
            text = shorten(drop_etymology(intro), WIKI_INTRO_CHARS)
            record = (score, number, title, text, redirects, is_it)
            push_best(popular, record, limit)
            if is_it:
                push_best(technical, record, it_limit)
    finally:
        if path != "-":
            handle.close()

    records = {record[1]: record for record in popular}
    records.update((record[1], record) for record in technical)
    # Technik zuerst, dann nach Beliebtheit.
    ranked = sorted(records.values(), key=lambda r: (r[5], r[0]), reverse=True)

    entries = {}
    strong = {}  # Wort (klein) -> (Schreibweise, Artikel mit diesem Titel)
    weak = {}  # Wort (klein) -> (Schreibweise, Artikel mit passender Weiterleitung)
    for record in ranked:
        title = record[2]
        entries[title] = record[3]
        key = title_key(title)
        if key:
            strong.setdefault(key.lower(), (key, []))[1].append(record)
        for redirect in record[4]:
            if redirect.lower() != key.lower():
                weak.setdefault(redirect.lower(), (redirect, []))[1].append(record)

    forms = {}
    for lower in strong.keys() | weak.keys():
        word, meanings = strong.get(lower, (None, []))
        other_word, others = weak.get(lower, (None, []))
        word = word or other_word
        # Heißt ein Artikel genau so, braucht es keine Weiterleitungen daneben.
        if not any(m[2].lower() == lower for m in meanings):
            meanings = meanings + others
        # „TLS“ meint zuerst „Transport Layer Security“, nicht einen Artikel, der TLS nur erwähnt.
        meanings = sorted(meanings, key=lambda r: (initials(r[2]) == word, r[5], r[0]), reverse=True)[:WIKI_MEANINGS]
        if len(meanings) == 1:
            if meanings[0][2] != word:
                forms[word] = {meanings[0][2]}
            continue
        for meaning in meanings:
            if meaning[2].lower() == lower:
                word = meaning[2]
        combined = "\n\n".join(f"{m[2]}\n{shorten(m[3], WIKI_MEANING_CHARS)}" for m in meanings)
        # Das Gerät sucht ohne Groß/Klein: nur ein Eintrag je Wort.
        for meaning in meanings:
            if meaning[2].lower() == lower:
                entries.pop(meaning[2], None)
        entries[word] = combined
    return entries, forms


def dictzip(data: bytes) -> bytes:
    """gzip mit RA-Feld: jeder Block lässt sich für sich entpacken."""
    count = max(1, (len(data) + CHUNK - 1) // CHUNK)
    if count > MAX_CHUNKS:
        raise ValueError(f"Wörterbuch zu groß für die Firmware: {count} Blöcke, erlaubt sind {MAX_CHUNKS}")
    compressor = zlib.compressobj(9, zlib.DEFLATED, -15)
    blocks = []
    for index in range(count):
        block = compressor.compress(data[index * CHUNK : (index + 1) * CHUNK])
        block += compressor.flush(zlib.Z_FULL_FLUSH)
        blocks.append(block)
    tail = compressor.flush(zlib.Z_FINISH)
    table = b"".join(struct.pack("<H", len(block)) for block in blocks)
    sub = struct.pack("<HHH", 1, CHUNK, count) + table
    extra = b"RA" + struct.pack("<H", len(sub)) + sub
    header = b"\x1f\x8b\x08\x04" + b"\0\0\0\0" + b"\x02\x03" + struct.pack("<H", len(extra)) + extra
    footer = struct.pack("<II", zlib.crc32(data), len(data) & 0xFFFFFFFF)
    return header + b"".join(blocks) + tail + footer


def sidecar(magic: bytes, source: bytes, suffix_bytes: int) -> bytes:
    """Sprungtabelle, wie sie Dictionary::buildSidecar sonst am Gerät erzeugt."""
    offsets = [0]
    count = position = 0
    while True:
        end = source.find(b"\0", position)
        if end < 0 or end + 1 + suffix_bytes > len(source):
            break
        position = end + 1 + suffix_bytes
        count += 1
        if count % SAMPLE_INTERVAL == 0 and position < len(source):
            offsets.append(position)
    header = struct.pack("<4s5I", magic, SIDECAR_VERSION, SAMPLE_INTERVAL, len(offsets), len(source), count)
    return header + struct.pack(f"<{len(offsets)}I", *offsets)


def describe(filename: str, content: bytes) -> dict:
    return {"name": filename, "size": len(content), "crc32": zlib.crc32(content)}


def write_stardict(out: Path, name: str, title: str, source: str, entries: dict, forms: dict):
    words = sorted(entries, key=sort_key)
    idx = bytearray()
    body = bytearray()
    for word in words:
        text = entries[word].encode("utf-8")
        idx += word.encode("utf-8") + b"\0" + struct.pack(">II", len(body), len(text))
        body += text

    ordinals = {word: number for number, word in enumerate(words)}
    synonyms = []
    for form, lemmas in forms.items():
        if form in ordinals or not usable_headword(form):
            continue
        targets = sorted((lemma for lemma in lemmas if lemma in ordinals), key=sort_key)
        if targets:
            synonyms.append((form, ordinals[targets[0]]))
    synonyms.sort(key=lambda pair: sort_key(pair[0]))
    syn = b"".join(form.encode("utf-8") + b"\0" + struct.pack(">I", number) for form, number in synonyms)

    ifo = [
        "StarDict's dict ifo file",
        "version=2.4.2",
        f"bookname={title}",
        f"wordcount={len(words)}",
        f"idxfilesize={len(idx)}",
        "sametypesequence=m",
    ]
    if synonyms:
        ifo.append(f"synwordcount={len(synonyms)}")

    files = {
        f"{name}.ifo": ("\n".join(ifo) + "\n").encode("utf-8"),
        f"{name}.idx": bytes(idx),
        f"{name}.dict.dz": dictzip(bytes(body)),
        f"{name}-LIZENZ.txt": (source + "\n").encode("utf-8"),
    }
    if synonyms:
        files[f"{name}.syn"] = syn
    # Eigene Liste im Katalog: ältere Firmware verwirft Einträge mit unbekannten Endungen in „files“.
    indexes = {f"{name}.qidx": sidecar(b"QIDX", bytes(idx), 8)}
    if synonyms:
        indexes[f"{name}.sidx"] = sidecar(b"SIDX", syn, 4)
    for filename, content in {**files, **indexes}.items():
        (out / filename).write_bytes(content)
    return [describe(*item) for item in files.items()], [describe(*item) for item in indexes.items()]


def probe(words: list, entries: dict, forms: dict) -> list:
    """Schlägt Wörter so nach wie das Gerät und meldet die fehlenden."""
    by_word = {word.lower(): word for word in entries}
    for form, lemmas in forms.items():
        targets = sorted((lemma for lemma in lemmas if lemma in entries), key=sort_key)
        if targets:
            by_word.setdefault(form.lower(), targets[0])
    missing = []
    for word in words:
        hit = by_word.get(word.lower())
        text = entries[hit].replace("\n", " | ")[:100] if hit else "FEHLT"
        print(f"  {word} -> {hit}: {text}")
        if not hit:
            missing.append(word)
    return missing


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--dictd", nargs=2, action="append", default=[], metavar=("NAME", "PRÄFIX"))
    parser.add_argument("--wiktextract", nargs=2, action="append", default=[], metavar=("NAME", "JSONL"))
    parser.add_argument("--cirrus", nargs=2, action="append", default=[], metavar=("NAME", "JSON"))
    parser.add_argument("--expect", default="", help="Wörter (mit Komma), die Wikipedia finden muss")
    parser.add_argument("--report", default="", help="Wörter (mit Komma), die nur gemeldet werden")
    parser.add_argument("--min-entries", type=int, default=1, help="darunter gilt eine Quelle als kaputt")
    parser.add_argument(
        "--base-url", default="https://github.com/0b-ivan/inx-4x-pro/releases/download/woerterbuecher/"
    )
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)

    catalog = []
    jobs = [(name, path, read_dictd) for name, path in args.dictd]
    jobs += [(name, path, read_wiktextract) for name, path in args.wiktextract]
    jobs += [(name, path, read_cirrus) for name, path in args.cirrus]
    for name, path, reader in jobs:
        if name not in SOURCES or len(name) > MAX_NAME:
            parser.error(f"Unbekannte Quelle {name}; bekannt: {', '.join(SOURCES)}")
        title, license_name, source = SOURCES[name]
        entries, forms = reader(path)
        if len(entries) < args.min_entries:
            parser.error(f"{name}: nur {len(entries)} Einträge aus {path}")
        if reader is read_cirrus:
            probe([w for w in args.report.split(",") if w], entries, forms)
            missing = probe([w for w in args.expect.split(",") if w], entries, forms)
            if missing:
                parser.error(f"{name}: Stichprobe nicht bestanden, es fehlen {', '.join(missing)}")
        files, indexes = write_stardict(args.out, name, title, source, entries, forms)
        catalog.append({"name": name, "title": title, "license": license_name, "files": files, "indexFiles": indexes})
        total = sum(item["size"] for item in files)
        print(f"{name}: {len(entries)} Wörter, {total / 1e6:.1f} MB")

    if not catalog:
        parser.error("Keine Quelle angegeben")
    manifest = {"version": 1, "baseUrl": args.base_url, "dictionaries": catalog}
    (args.out / "dictionaries.json").write_text(
        json.dumps(manifest, ensure_ascii=False, indent=1) + "\n", encoding="utf-8"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
