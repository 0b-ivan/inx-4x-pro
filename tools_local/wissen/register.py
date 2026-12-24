#!/usr/bin/env python3
"""Prototyp: Suche über alle Bücher und Begriffsregister als eine HTML-Datei.

    python3 register.py <Ordner mit EPUBs>

Braucht keine Installation. Die EPUBs werden nur gelesen.
"""

import argparse
import collections
import json
import sys
from pathlib import Path

import verweise

STELLEN_JE_BUCH = 3


def einlesen(ordner):
    buecher, passagen = [], []
    for pfad in sorted(ordner.rglob("*.epub")):
        try:
            titel, teile = verweise.epub_lesen(pfad)
        except Exception as fehler:  # ein defektes Buch soll den Lauf nicht beenden
            print(f"Übersprungen: {pfad.name}: {fehler}", file=sys.stderr)
            continue
        for t in teile:
            t["buch"] = len(buecher)
        if teile:
            buecher.append(titel)
            passagen.extend(teile)
    return buecher, passagen


def register(passagen, buecher, anzahl):
    """Je Begriff die ergiebigsten Stellen in jedem Buch."""
    liste = verweise.begriffe(passagen, buecher, anzahl)
    gesucht = {b.lower(): collections.defaultdict(list) for _, b, _ in liste}
    for i, p in enumerate(passagen):
        zahlen = collections.Counter(m.group(0).lower() for m in verweise.WORT.finditer(p["text"]))
        for wort, c in zahlen.items():
            if wort in gesucht:
                gesucht[wort][p["buch"]].append((c, i))
    # Einfache Beugungen ("Projekt", "Projekten") stehen nur einmal im Register.
    for wort in sorted(gesucht, key=len, reverse=True):
        for endung in ("en", "n", "e", "s"):
            stamm = wort[: -len(endung)]
            if wort.endswith(endung) and stamm in gesucht:
                for buch, treffer in gesucht.pop(wort).items():
                    gesucht[stamm][buch].extend(treffer)
                break
    eintraege = []
    for _, begriff, _ in liste:
        if begriff.lower() not in gesucht:
            continue
        stellen = []
        for _, treffer in sorted(gesucht[begriff.lower()].items()):
            stellen.extend(i for _, i in sorted(treffer, key=lambda t: (-t[0], t[1]))[:STELLEN_JE_BUCH])
        eintraege.append([begriff, stellen])
    return sorted(eintraege, key=lambda e: e[0].lower())


SEITE = """<!doctype html><html lang="de"><meta charset="utf-8"><meta name="viewport" content="width=device-width">
<title>Bücher durchsuchen</title>
<style>body{font:16px/1.5 system-ui;max-width:52rem;margin:2rem auto;padding:0 1rem}
input{font:inherit;width:100%;box-sizing:border-box;padding:.5rem}button{font:inherit;margin:.15rem;padding:.1rem .6rem}
article{border-top:1px solid #ccc;padding:.5rem 0}small{color:#666}h2{margin-bottom:0}</style>
<h1>Bücher durchsuchen</h1><input id="q" type="search" placeholder="Wörter eingeben, alle müssen vorkommen" autofocus>
<div id="treffer"></div><h2>Begriffsregister</h2><div id="register"></div>
<script id="daten" type="application/json">__DATEN__</script>
<script>
const D=JSON.parse(document.getElementById('daten').textContent);
const klein=D.passagen.map(p=>p[3].toLowerCase());
const ziel=document.getElementById('treffer'),q=document.getElementById('q');
function el(tag,text){const e=document.createElement(tag);e.textContent=text;return e}
function zeige(kopf,ids){ziel.replaceChildren(el('h2',kopf));
 for(const i of ids){const [b,kapitel,absatz,text]=D.passagen[i];const a=el('article','');
  a.append(el('small',D.buecher[b]+' · '+kapitel+' · Absatz '+absatz),el('p',text));ziel.append(a)}}
const FUELL=new Set(D.fuellwoerter);
function maske(x){return x.replace(/[.*+?^${}()|[\\]\\\\]/g,'\\\\$&')}
function ganz(x){return new RegExp('(?<![\\\\p{L}\\\\p{N}])(?:'+x+')(?![\\\\p{L}\\\\p{N}])','gu')}
// Kurze Wörter und Abkürzungen nur als ganzes Wort: "ci" steckt sonst auch in "speziell".
function zaehler(x){if(x.length>3&&!x.includes('/'))return t=>t.split(x).length-1;
 const r=ganz(maske(x));return t=>(t.match(r)||[]).length}
// Langformen aus den Büchern selbst: "Continuous Integration (CI)".
function langformen(k){const r=new RegExp('((?:\\\\p{Lu}[\\\\p{L}]+[ -]){1,3}\\\\p{Lu}[\\\\p{L}]+) \\\\('+maske(k.toUpperCase())+'\\\\)','gu');
 const f=new Set();for(const p of D.passagen)for(const m of p[3].matchAll(r)){const teile=m[1].split(/[ -]/).slice(-k.length);
  if(teile.map(t=>t[0].toLowerCase()).join('')===k)f.add(teile.join(' ').toLowerCase())}
 return [...f]}
// Ein Begriff zählt selbst, als Langform oder, bei "ci/cd", wenn alle Teile vorkommen.
function treffer(x){const direkt=zaehler(x),teile=x.split('/').filter(t=>t);
 const gruppen=teile.map(t=>[zaehler(t),...(t.length<=4?langformen(t):[]).map(zaehler)]);
 return s=>direkt(s)*2+Math.min(...gruppen.map(g=>g.reduce((a,f)=>a+f(s),0)))}
// Wo ein Begriff erklärt wird, steht er vor "ist" oder "steht für" oder in der Überschrift.
function erklaert(x,i){const n=ganz(maske(x));if(D.passagen[i][1].toLowerCase().match(n))return true;
 return ganz('(?:unter )?'+maske(x)+'(?: \\\\([^)]*\\\\))? (?:ist|sind|steht für|bezeichnet|bedeutet|versteht man)').test(klein[i])}
function suche(){const alles=q.value.toLowerCase().split(/[^\\p{L}\\p{N}\\/+-]+/u).filter(x=>x.length>1);
 // Besteht die Eingabe nur aus Füllwörtern, werden sie doch gesucht.
 const fach=alles.filter(x=>!FUELL.has(x)),w=fach.length?fach:alles;
 if(!w.length){ziel.replaceChildren();return}
 const frage=/^\\s*(was (ist|sind|bedeutet|heißt)|what (is|are)) /i.test(q.value);
 const zahl=w.map(x=>{const f=treffer(x);return klein.map(f)});
 const idf=zahl.map(z=>Math.log(1+klein.length/(1+z.filter(c=>c).length)));
 const alle=[];klein.forEach((s,i)=>{const n=zahl.filter(z=>z[i]).length;if(!n)return;
  let wert=zahl.reduce((a,z,k)=>a+Math.log(1+z[i])*idf[k],0);
  if(frage)wert+=w.filter(x=>[x,...x.split('/')].some(t=>t&&erklaert(t,i))).length*10;
  alle.push([n,wert,i])});
 // Enthält keine Passage alle Wörter, zählen die mit den meisten.
 const beste=alle.reduce((a,x)=>Math.max(a,x[0]),0),t=alle.filter(x=>x[0]===beste);
 t.sort((a,b)=>b[1]-a[1]);
 const art=beste===w.length?'':' mit '+beste+' von '+w.length+' Wörtern';
 zeige(t.length+' Treffer'+art+(t.length>30?', die besten 30':''),t.slice(0,30).map(x=>x[2]))}
q.addEventListener('input',suche);
for(const [begriff,ids] of D.register){const k=el('button',begriff);
 k.onclick=()=>{zeige(begriff,ids);scrollTo(0,0)};document.getElementById('register').append(k)}
</script></html>"""


def seite(buecher, passagen, eintraege):
    daten = {
        "buecher": buecher,
        "passagen": [[p["buch"], p["kopf"] or "Kapitel %d" % p["kapitel"], p["absatz"], p["text"]] for p in passagen],
        "register": eintraege,
        "fuellwoerter": sorted(verweise.STOPP),
    }
    # "<" maskiert, damit Buchtext das Skript-Element nicht beenden kann.
    return SEITE.replace("__DATEN__", json.dumps(daten, ensure_ascii=False).replace("<", "\\u003c"))


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("ordner", type=Path)
    ap.add_argument("--begriffe", type=int, default=300)
    ap.add_argument("--ausgabe", type=Path, default=Path("register.html"))
    args = ap.parse_args(argv)
    buecher, passagen = einlesen(args.ordner)
    if not passagen:
        sys.exit("Kein lesbares EPUB gefunden.")
    eintraege = register(passagen, buecher, args.begriffe)
    args.ausgabe.write_text(seite(buecher, passagen, eintraege), encoding="utf-8")
    print(json.dumps({"buecher": len(buecher), "passagen": len(passagen), "begriffe": len(eintraege)}))
    print(f"Fertig: {args.ausgabe.resolve()}")


if __name__ == "__main__":
    main()
