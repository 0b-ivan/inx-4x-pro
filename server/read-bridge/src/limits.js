// Ratenbegrenzung. Der Zustand liegt im Speicher des Durable Objects, weil
// dieses nach wenigen Sekunden Leerlauf aus dem RAM fliegt.

// Gleitendes Fenster: höchstens `limit` Treffer je `perS` Sekunden.
export async function allow(storage, name, key, limit, perS, now = Date.now() / 1000) {
  const id = `window:${name}:${key}`;
  const hits = ((await storage.get(id))?.hits || []).filter((t) => t > now - perS);
  const ok = hits.length < limit;
  if (ok) hits.push(now);
  await storage.put(id, { hits, until: now + perS });
  return ok;
}

// Exponentielle Sperre je Benutzername, getrieben von FEHLversuchen:
// zwei frei, dann 30 s, 1 min, 2 min ... höchstens 1 h.
export const FREE_FAILURES = 2;
const BASE_S = 30;
const MAX_S = 3600;
const FORGET_S = 86400;

export async function lockedFor(storage, key, now = Date.now() / 1000) {
  const entry = await storage.get(`lock:${key}`);
  if (!entry || now - entry.last >= FORGET_S) return 0;
  const charged = entry.failures - FREE_FAILURES;
  if (charged <= 0) return 0;
  return Math.max(0, Math.min(MAX_S, BASE_S * 2 ** (charged - 1)) - (now - entry.last));
}

export async function recordFailure(storage, key, now = Date.now() / 1000) {
  const entry = await storage.get(`lock:${key}`);
  const failures = entry && now - entry.last < FORGET_S ? entry.failures + 1 : 1;
  await storage.put(`lock:${key}`, { failures, last: now, until: now + FORGET_S });
}

export async function recordSuccess(storage, key) {
  await storage.delete(`lock:${key}`);
}

// Abgelaufene Einträge wegräumen, sonst wächst der Speicher mit jedem Scanner.
export async function sweep(storage, prefixes, now = Date.now() / 1000) {
  for (const prefix of prefixes) {
    for (const [key, value] of await storage.list({ prefix })) {
      if ((value.until ?? 0) < now) await storage.delete(key);
    }
  }
}
