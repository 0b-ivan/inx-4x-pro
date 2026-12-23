// Ein Sync-Durchlauf: erst die Absichten raus, dann das Delta rein, Text
// umwandeln, Zusammenfassung zurück. Das Archivieren läuft VOR dem Auflisten,
// sonst kommt ein gerade archivierter Artikel in derselben Antwort zurück.
// Es gibt keinen Spiegel der Leseliste, nur einen Cache des umgewandelten Texts.

import * as art from "./article.js";
import { ApiError, LIST_LIMIT, composeHave } from "./instapaper.js";

// Workers Free erlaubt 50 ausgehende Anfragen je Aufruf:
// 20 Archivierungen + 1 Liste + 25 Texte = 46.
export const MAX_ARCHIVE_PER_SYNC = 20;
export const MAX_FETCH_PER_SYNC = 25;
// Bibliotheksgrenze des Geräts (InstapaperLibrary::kMaxArticles).
export const MAX_ARTICLES = 120;
// Ein Zeitstempel so weit in der Zukunft heißt: die Geräteuhr geht falsch.
export const MAX_CLOCK_SKEW_S = 86400;
// Unter der Wertgrenze des Durable-Object-Speichers (2 MB).
const MAX_TEXT_BYTES = 1_500_000;

// Eine Ablehnung mit einem Satz, den der Nutzer wörtlich sehen darf.
export class Refused extends Error {}

export function sanitizeHave(entries, now = Math.floor(Date.now() / 1000)) {
  const out = [];
  for (const e of entries.slice(0, MAX_ARTICLES)) {
    const id = Math.trunc(Number(e?.id));
    if (e?.id === null || !Number.isFinite(id)) continue;
    let progressAt = Math.trunc(Number(e.progressAt) || 0);
    let progress = Number(e.progress) || 0;
    if (progressAt > now + MAX_CLOCK_SKEW_S) {
      progressAt = 0;
      progress = 0;
    }
    out.push({ id, hash: String(e.hash || ""), progress, progressAt });
  }
  return out;
}

export function safeHash(hash) {
  return String(hash).replace(/[^\p{L}\p{N}]/gu, "").slice(0, 32) || "none";
}

export const textKey = (uid, id) => `text:${uid}:${id}`;

async function sha16(text) {
  const digest = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(text));
  return [...new Uint8Array(digest)].slice(0, 8).map((b) => b.toString(16).padStart(2, "0")).join("");
}

// Instapapers Hash folgt URL, Titel, Beschreibung und Fortschritt, nicht dem
// Inhalt. Neuer Hash bei gleicher URL heißt: Text wiederverwenden.
async function fetchText(client, storage, key, cached, bookmark, hash) {
  if (cached?.hash === hash) return cached;
  const url = String(bookmark.url || "");
  if (cached && url && cached.url === url) {
    const moved = { ...cached, hash };
    await storage.put(key, moved);
    return moved;
  }
  const converted = art.convert(await client.getText(bookmark.bookmark_id));
  if (new TextEncoder().encode(converted.text).length > MAX_TEXT_BYTES) {
    throw new art.Unconvertible("This article is too long for the reader.");
  }
  const entry = { hash, url, renderable: converted.renderable, text: converted.text };
  await storage.put(key, entry);
  return entry;
}

export async function syncCycle({ client, storage, uid }, have, archiveIds) {
  const archived = [];
  const failed = [];
  for (const raw of archiveIds.slice(0, MAX_ARCHIVE_PER_SYNC)) {
    const id = Math.trunc(Number(raw));
    if (raw === null || !Number.isFinite(id)) continue;
    try {
      await client.archive(id);
      archived.push(id);
    } catch (e) {
      if (!(e instanceof ApiError)) throw e;
      // 1241 = kein solches Lesezeichen: für ein Archivieren schon erledigt.
      if (e.code === 1241) archived.push(id);
      else failed.push({ id, why: e.message });
    }
  }

  const clean = sanitizeHave(have);
  let data;
  try {
    data = await client.bookmarksList(composeHave(clean));
  } catch (e) {
    if (e instanceof ApiError) throw new Refused(e.message);
    throw e;
  }
  const bookmarks = (data.bookmarks || []).filter((b) => b && Number.isFinite(Number(b.bookmark_id)));
  let deleteIds = (data.delete_ids || []).map(Number).filter(Number.isFinite);

  // War das Listenfenster voll, sind "Löschungen" keine. Weil `have`
  // Unverändertes unterdrückt, wird die Fenstergröße von unten gezählt.
  const haveIds = new Set(clean.map((e) => e.id));
  const returnedNew = new Set(bookmarks.map((b) => Number(b.bookmark_id)).filter((id) => !haveIds.has(id)));
  if (deleteIds.length && haveIds.size - deleteIds.length + returnedNew.size >= LIST_LIMIT) deleteIds = [];

  const articles = [];
  let fetched = 0;
  let withheld = 0;
  for (const bm of bookmarks) {
    const id = Number(bm.bookmark_id);
    const hash = String(bm.hash || "");
    const key = textKey(uid, id);
    const cached = await storage.get(key);
    const hit = cached?.hash === hash;
    if (!hit && fetched >= MAX_FETCH_PER_SYNC) {
      withheld++;
      continue;
    }
    let entry;
    try {
      entry = await fetchText(client, storage, key, cached, bm, hash);
    } catch (e) {
      if (e instanceof ApiError || e instanceof art.Unconvertible) {
        failed.push({ id, why: e.message });
      } else {
        console.error(`converting ${id} failed`, e);
        failed.push({ id, why: "This one could not be prepared for the reader." });
      }
      continue;
    }
    if (!hit) fetched++;
    const url = String(bm.url || "");
    const words = art.wordCount(entry.text);
    articles.push({
      id,
      hash,
      title: art.cleanTitle(bm.title) || art.domainOf(url) || "Untitled",
      url,
      domain: art.domainOf(url),
      savedAt: Math.trunc(Number(bm.time) || 0),
      progress: Number(bm.progress) || 0,
      progressAt: Math.trunc(Number(bm.progress_timestamp) || 0),
      bytes: new TextEncoder().encode(entry.text).length,
      words,
      minutes: art.readingMinutes(words),
      renderable: entry.renderable,
      sha: await sha16(entry.text),
    });
  }

  for (const id of deleteIds) await storage.delete(textKey(uid, id));

  return { articles, deleteIds, archived, failed, withheld, syncedAt: Math.floor(Date.now() / 1000) };
}
