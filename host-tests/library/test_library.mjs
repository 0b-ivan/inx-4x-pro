import assert from "node:assert/strict";
import test from "node:test";

import worker from "../../server/library/src/index.js";
import { PAGE_SIZE, describe, fold } from "../../server/library/src/text.js";

// R2-Attrappe mit kleiner Seitengröße, damit der Cursor mitgetestet wird.
function bucket(keys) {
  return {
    async list({ cursor } = {}) {
      const start = Number(cursor || 0);
      const end = start + 7;
      return { objects: keys.slice(start, end).map((key) => ({ key })), truncated: end < keys.length, cursor: String(end) };
    },
    async get(key) {
      return keys.includes(key) ? { body: `Inhalt:${key}`, size: Buffer.byteLength(`Inhalt:${key}`) } : null;
    },
  };
}

const KEYS = ["Franz Kafka - Der Process.epub", "Krimis/Jürg Größe - Über <Tom> & Jerry.epub", "notizen.txt"];
const env = (keys = KEYS) => ({ BOOKS: bucket(keys), LIBRARY_USER: "leser", LIBRARY_PASSWORD: "gehe:im ü" });
const auth = { Authorization: `Basic ${Buffer.from("leser:gehe:im ü").toString("base64")}` };
const get = (path, e = env(), headers = auth) => worker.fetch(new Request(`https://lib.test${path}`, { headers }), e);

test("ohne oder mit falschem Passwort gibt es nichts", async () => {
  for (const headers of [{}, { Authorization: "Basic !!!" }, { Authorization: `Basic ${btoa("leser:falsch")}` }]) {
    assert.equal((await get("/opds", env(), headers)).status, 401);
    assert.equal((await get(`/get/${encodeURIComponent(KEYS[0])}`, env(), headers)).status, 401);
  }
});

test("fehlende Secrets lassen die Bibliothek zu", async () => {
  assert.equal((await get("/opds", { BOOKS: bucket(KEYS) })).status, 503);
  assert.equal((await get("/healthz", { BOOKS: bucket(KEYS) }, {})).status, 200);
});

test("Katalog listet nur EPUBs, escaped XML und bietet die Suche an", async () => {
  const xml = await (await get("/opds")).text();
  assert.equal(xml.match(/<entry>/g).length, 2);
  assert.match(xml, /href="https:\/\/lib\.test\/opds\?q=\{searchTerms\}"/);
  assert.match(xml, /<title>Über &lt;Tom&gt; &amp; Jerry<\/title><author><name>Jürg Größe<\/name>/);
  assert.doesNotMatch(xml, /notizen/);
});

test("Suche ignoriert Akzente, ß und Reihenfolge", async () => {
  const xml = await (await get("/opds?q=uber%20grosse%20KRIMIS")).text();
  assert.equal(xml.match(/<entry>/g).length, 1);
  assert.match(await (await get("/opds?q=zzz")).text(), /<subtitle>Nichts gefunden: zzz<\/subtitle>/);
});

test("Seiten verlinken vor und zurück und behalten die Suche", async () => {
  const keys = Array.from({ length: PAGE_SIZE + 5 }, (_, i) => `A - Band ${String(i).padStart(3, "0")}.epub`);
  const first = await (await get("/opds?q=band", env(keys))).text();
  assert.equal(first.match(/<entry>/g).length, PAGE_SIZE);
  assert.match(first, /rel="next"[^>]*q=band&amp;page=2/);
  const second = await (await get("/opds?q=band&page=2", env(keys))).text();
  assert.equal(second.match(/<entry>/g).length, 5);
  assert.match(second, /rel="previous"/);
  assert.doesNotMatch(second, /rel="next"/);
});

test("Download-Link aus dem Katalog liefert die Datei", async () => {
  const xml = await (await get("/opds?q=jerry")).text();
  const href = xml.match(/opds-spec\.org\/acquisition"[^>]*href="([^"]+)"/)[1];
  assert.ok(href.includes(".epub"));
  const response = await get(new URL(href).pathname);
  assert.equal(await response.text(), `Inhalt:${KEYS[1]}`);
  assert.equal(response.headers.get("Content-Type"), "application/epub+zip");
  assert.equal((await get("/get/notizen.txt")).status, 404);
  assert.equal((await get("/get/%E0%A4%A")).status, 400);
});

test("Name und Faltung", () => {
  assert.deepEqual(describe("x/Ohne Autor.epub"), { author: "", title: "Ohne Autor" });
  assert.equal(fold("Ärger Straße"), "arger strasse");
});
