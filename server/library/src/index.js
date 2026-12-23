// Private Bibliothek als OPDS-Katalog: EPUBs liegen in R2, gesucht wird im
// Dateinamen. Alles außer /healthz verlangt HTTP Basic Auth.

import { PAGE_SIZE, describe, fold } from "./text.js";

const FEED_TYPE = "application/atom+xml;profile=opds-catalog;charset=utf-8";

async function digest(text) {
  return new Uint8Array(await crypto.subtle.digest("SHA-256", new TextEncoder().encode(text)));
}

// Vergleicht Hashes, damit die Laufzeit nichts über Länge oder Inhalt verrät.
async function sameSecret(a, b) {
  const [x, y] = await Promise.all([digest(a), digest(b)]);
  let diff = 0;
  for (let i = 0; i < x.length; i++) diff |= x[i] ^ y[i];
  return diff === 0;
}

async function authorized(request, env) {
  const [scheme, encoded] = (request.headers.get("Authorization") || "").split(" ");
  if (scheme !== "Basic" || !encoded) return false;
  let given;
  try {
    given = new TextDecoder().decode(Uint8Array.from(atob(encoded), (c) => c.charCodeAt(0)));
  } catch {
    return false;
  }
  return sameSecret(given, `${env.LIBRARY_USER}:${env.LIBRARY_PASSWORD}`);
}

function escapeXml(text) {
  return text
    .replace(/[\u0000-\u0008\u000B\u000C\u000E-\u001F\uFFFE\uFFFF]/g, "")
    .replace(/&/g, "&amp;")
    .replace(/</g, "&lt;")
    .replace(/>/g, "&gt;")
    .replace(/"/g, "&quot;");
}

async function listBooks(bucket) {
  const books = [];
  let cursor;
  do {
    const page = await bucket.list({ cursor });
    for (const { key } of page.objects) {
      if (key.toLowerCase().endsWith(".epub")) books.push({ key, ...describe(key) });
    }
    cursor = page.truncated ? page.cursor : undefined;
  } while (cursor);
  return books.sort((a, b) => a.title.localeCompare(b.title, "de") || a.author.localeCompare(b.author, "de"));
}

function renderEntry(origin, book) {
  const href = `${origin}/get/${book.key.split("/").map(encodeURIComponent).join("/")}`;
  const author = book.author ? `<author><name>${escapeXml(book.author)}</name></author>` : "";
  return `<entry><title>${escapeXml(book.title)}</title>${author}<id>${escapeXml(href)}</id>` +
    `<link rel="http://opds-spec.org/acquisition" type="application/epub+zip" href="${escapeXml(href)}"/></entry>`;
}

async function feed(url, env) {
  const query = (url.searchParams.get("q") || "").trim();
  const words = fold(query).split(/\s+/).filter(Boolean);
  const all = await listBooks(env.BOOKS);
  const hits = words.length
    ? all.filter((book) => {
        const haystack = fold(book.key.normalize("NFC"));
        return words.every((word) => haystack.includes(word));
      })
    : all;

  const pages = Math.max(1, Math.ceil(hits.length / PAGE_SIZE));
  const page = Math.min(pages, Math.max(1, Number.parseInt(url.searchParams.get("page"), 10) || 1));
  const link = (rel, number) => {
    const target = new URL("/opds", url.origin);
    if (query) target.searchParams.set("q", query);
    target.searchParams.set("page", String(number));
    return `<link rel="${rel}" type="${FEED_TYPE}" href="${escapeXml(target.href)}"/>`;
  };

  let subtitle = "";
  if (!hits.length) subtitle = query ? `Nichts gefunden: ${query}` : "Noch keine Bücher hochgeladen";

  const xml = '<?xml version="1.0" encoding="utf-8"?>' +
    '<feed xmlns="http://www.w3.org/2005/Atom">' +
    `<id>${escapeXml(url.origin)}/opds</id><title>Meine Bibliothek</title>` +
    `<updated>${new Date().toISOString()}</updated>` +
    (subtitle ? `<subtitle>${escapeXml(subtitle)}</subtitle>` : "") +
    // Die Klammern bleiben unkodiert: daran erkennt die Firmware die Vorlage.
    `<link rel="search" type="${FEED_TYPE}" href="${escapeXml(url.origin)}/opds?q={searchTerms}"/>` +
    (page > 1 ? link("previous", page - 1) : "") +
    (page < pages ? link("next", page + 1) : "") +
    hits.slice((page - 1) * PAGE_SIZE, page * PAGE_SIZE).map((book) => renderEntry(url.origin, book)).join("") +
    "</feed>";

  return new Response(xml, { headers: { "Content-Type": FEED_TYPE, "Cache-Control": "no-store" } });
}

async function download(url, env) {
  let key;
  try {
    key = url.pathname.slice("/get/".length).split("/").map(decodeURIComponent).join("/");
  } catch {
    return new Response("Ungültiger Pfad", { status: 400 });
  }
  if (!key.toLowerCase().endsWith(".epub")) return new Response("Nicht gefunden", { status: 404 });
  const object = await env.BOOKS.get(key);
  if (!object) return new Response("Nicht gefunden", { status: 404 });
  return new Response(object.body, {
    headers: {
      "Content-Type": "application/epub+zip",
      "Content-Length": String(object.size),
      "Cache-Control": "no-store",
    },
  });
}

export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    if (request.method !== "GET") return new Response("Nur GET", { status: 405 });
    if (url.pathname === "/healthz") return new Response("ok");
    // Ohne beide Secrets bleibt die Bibliothek zu.
    if (!env.LIBRARY_USER || !env.LIBRARY_PASSWORD) return new Response("Nicht eingerichtet", { status: 503 });
    if (!(await authorized(request, env))) {
      return new Response("Anmeldung nötig", {
        status: 401,
        headers: { "WWW-Authenticate": 'Basic realm="Bibliothek", charset="UTF-8"' },
      });
    }
    if (url.pathname === "/opds") return feed(url, env);
    if (url.pathname.startsWith("/get/")) return download(url, env);
    return new Response("Nicht gefunden", { status: 404 });
  },
};
