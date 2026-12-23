// Instapapers Textansicht (HTML) -> das flache Dokument, das das Display zeichnet.
//
// 1. Glätten: Absätze durch Leerzeile getrennt, Listenpunkte mit "- ", <pre>
//    behält seine Umbrüche, Bilder und figure fallen weg.
// 2. Typografie auf ASCII falten: ein Glyph außerhalb des Schriftschnitts
//    zeichnet auf dem Panel gar nichts.
// 3. Urteilen, ob das Panel den Text überhaupt darstellen kann.

import { decodeEntities } from "./entities.js";

const SKIP_TAGS = new Set([
  "script", "style", "noscript", "svg", "iframe", "video", "audio", "form", "figure", "aside", "nav", "head",
]);

// Tags, die den Absatz beenden. Alles andere gilt als inline.
const BLOCK_TAGS = new Set([
  "p", "div", "h1", "h2", "h3", "h4", "h5", "h6", "li", "ul", "ol", "blockquote", "pre", "section", "article",
  "header", "footer", "table", "tr", "td", "th", "hr", "dl", "dt", "dd", "figcaption",
]);

// Feste Ersetzungen statt Unicode-Zerlegung: ein Geviertstrich wird zu "--".
const FOLDS = new Map(Object.entries({
  "\u2018": "'", "\u2019": "'", "\u201a": "'", "\u201b": "'", "\u201c": '"', "\u201d": '"', "\u201e": '"',
  "\u2032": "'", "\u2033": '"', "\u2013": "-", "\u2014": "--", "\u2015": "--", "\u2212": "-", "\u2026": "...",
  "\u00a0": " ", "\u2007": " ", "\u2009": " ", "\u200a": " ", "\u202f": " ", "\u2002": " ",
  "\u200b": "", "\u200c": "", "\u200d": "", "\ufeff": "", "\u2022": "-", "\u00b7": "-", "\u2010": "-",
  "\u2011": "-", "\u00ad": "", "\u2044": "/", "\u00ab": '"', "\u00bb": '"', "\u2039": "'", "\u203a": "'",
  "\u2122": "(TM)", "\u00ae": "(R)", "\u2190": "<-", "\u2192": "->", "\u2264": "<=", "\u2265": ">=",
  "\u00d7": "x",
}));

export const WORDS_PER_MINUTE = 220;
export const MIN_USEFUL_CHARS = 120;
export const MAX_EXOTIC_RATIO = 0.15;

const START_TAG = /<([a-zA-Z][^\s/>]*)((?:[^>"']|"[^"]*"|'[^']*')*)>/y;
const END_TAG = /<\/([a-zA-Z][^\s/>]*)[^>]*>/y;

// Zerlegt HTML in Start-, End- und Textereignisse. Fehlerhaftes Markup wird
// nie zum Fehler, sondern zu Text oder wird übersprungen.
function tokenize(markup, on) {
  let pos = 0;
  let text = "";
  const emitText = () => {
    if (text) on.data(decodeEntities(text));
    text = "";
  };
  const skipPast = (needle, from) => {
    const at = markup.indexOf(needle, from);
    pos = at < 0 ? markup.length : at + needle.length;
  };
  while (pos < markup.length) {
    const lt = markup.indexOf("<", pos);
    if (lt < 0) {
      text += markup.slice(pos);
      break;
    }
    text += markup.slice(pos, lt);
    if (markup.startsWith("<!--", lt)) {
      emitText();
      skipPast("-->", lt + 4);
      continue;
    }
    if (markup[lt + 1] === "!" || markup[lt + 1] === "?") {
      emitText();
      skipPast(">", lt + 2);
      continue;
    }
    START_TAG.lastIndex = lt;
    let match = START_TAG.exec(markup);
    if (match) {
      emitText();
      const tag = match[1].toLowerCase();
      const selfClosing = match[2].endsWith("/");
      pos = START_TAG.lastIndex;
      on.start(tag, selfClosing);
      if (!selfClosing && (tag === "script" || tag === "style")) {
        const close = new RegExp(`</${tag}[^>]*>`, "ig");
        close.lastIndex = pos;
        const end = close.exec(markup);
        pos = end ? close.lastIndex : markup.length;
        on.end(tag);
      }
      continue;
    }
    END_TAG.lastIndex = lt;
    match = END_TAG.exec(markup);
    if (match) {
      emitText();
      pos = END_TAG.lastIndex;
      on.end(match[1].toLowerCase());
      continue;
    }
    text += "<";
    pos = lt + 1;
  }
  emitText();
}

function blocksOf(markup) {
  const blocks = [];
  let buffer = "";
  let skip = 0;
  let pre = 0;
  let prefix = "";
  const flush = () => {
    let text = buffer;
    buffer = "";
    text = pre ? text.replace(/^\n+|\n+$/g, "") : text.replace(/\n/g, " ").replace(/[ \t\r\f\v]+/g, " ").trim();
    if (text) blocks.push(text);
  };
  tokenize(markup, {
    start(tag, selfClosing) {
      if (selfClosing) {
        if (tag === "br" && !skip) buffer += pre ? "\n" : " ";
        return;
      }
      if (SKIP_TAGS.has(tag)) {
        skip++;
        return;
      }
      if (skip) return;
      if (tag === "br") {
        buffer += pre ? "\n" : " ";
        return;
      }
      if (BLOCK_TAGS.has(tag)) {
        flush();
        if (tag === "pre") pre++;
        if (tag === "li") prefix = "- ";
      }
    },
    end(tag) {
      if (SKIP_TAGS.has(tag)) {
        skip = Math.max(0, skip - 1);
        return;
      }
      if (skip) return;
      if (BLOCK_TAGS.has(tag)) {
        flush();
        if (tag === "pre") pre = Math.max(0, pre - 1);
      }
    },
    data(data) {
      if (skip) return;
      if (prefix && data.trim()) {
        buffer += prefix;
        prefix = "";
      }
      buffer += data;
    },
  });
  flush();
  return blocks;
}

// Akzentbuchstaben bleiben: der Schnitt deckt Latin-1 ab.
export function foldTypography(text) {
  let out = "";
  for (const ch of text) {
    const folded = FOLDS.get(ch);
    if (folded !== undefined) out += folded;
    else if (ch === "\n" || ch === "\t" || ch >= " ") out += ch;
  }
  return out;
}

export function flatten(markup) {
  return foldTypography(blocksOf(markup).join("\n\n"))
    .replace(/[ \t]+\n/g, "\n")
    .replace(/\n{3,}/g, "\n\n")
    .trim();
}

// Anteil der Buchstaben außerhalb von Latin-1. Nur Buchstaben zählen.
export function exoticRatio(text) {
  let letters = 0;
  let exotic = 0;
  for (const ch of text) {
    if (!/\p{L}/u.test(ch)) continue;
    letters++;
    if (ch.codePointAt(0) > 0xff) exotic++;
  }
  return letters ? exotic / letters : 0;
}

export function wordCount(text) {
  return text.split(/\s+/).filter(Boolean).length;
}

// Kaufmännisches Runden zur geraden Zahl, mindestens eine Minute.
export function readingMinutes(words) {
  const exact = words / WORDS_PER_MINUTE;
  let rounded = Math.round(exact);
  if (rounded - exact === 0.5 && rounded % 2) rounded--;
  return Math.max(1, rounded);
}

export function domainOf(url) {
  if (!url) return "";
  if (url.startsWith("instapaper://")) return "saved by email";
  let host = url.replace(/^[a-zA-Z][a-zA-Z0-9+.-]*:\/\//, "").split("/")[0].split("?")[0];
  host = host.slice(host.lastIndexOf("@") + 1).split(":")[0];
  if (host.startsWith("www.")) host = host.slice(4);
  return host.toLowerCase();
}

export class Unconvertible extends Error {}

export function convert(markup) {
  const text = flatten(markup);
  if (text.length < MIN_USEFUL_CHARS) throw new Unconvertible("Instapaper had no readable text for this one.");
  const words = wordCount(text);
  return { text, words, minutes: readingMinutes(words), renderable: exoticRatio(text) <= MAX_EXOTIC_RATIO };
}

// Ein Tab im Titel würde den tabgetrennten Index auf der Karte zerlegen.
export function cleanTitle(title) {
  return foldTypography(decodeEntities(title || "")).replace(/\t/g, " ").trim();
}
