// Die HTTP-Oberfläche: eine kleine für Menschen (Browser, Sitzungscookie) und
// eine für das Gerät (Bearer-Token). Das Gerät zeigt Fehlermeldungen wörtlich
// an, deshalb ist jede Ablehnung ein Satz (auf Englisch, wie die Firmware).
//
// Speicher (`storage`): get/put/delete/list wie beim Durable Object.
//   user:<uid>          Instapaper-Token (versiegelt), Status
//   device:<tokenHash>  uid, Name, Zeitstempel
//   text:<uid>:<id>     umgewandelter Artikeltext
//   pair:<code>, job:<id>, window:*, lock:*

import { randomToken, seal, sha256Hex, unseal } from "./crypto.js";
import { Refused, safeHash, syncCycle, textKey } from "./engine.js";
import { ApiError, Instapaper, NotConfigured } from "./instapaper.js";
import * as limits from "./limits.js";

const MAX_SYNC_BODY = 256 * 1024;
const CODE_ALPHABET = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
const CODE_TTL_S = 300;
const SESSION_TTL_S = 86400;
const JOB_TTL_S = 3600;
const RESTARTED = "The bridge restarted mid-sync. Nothing was lost; sync again.";

const now = () => Math.floor(Date.now() / 1000);

const json = (body, status = 200) => Response.json(body, { status });
const redirect = (location, status = 303, headers = {}) =>
  new Response(null, { status, headers: { Location: location, ...headers } });

function escapeHtml(text) {
  return String(text).replace(/[&<>"']/g, (c) => `&#${c.charCodeAt(0)};`);
}

function page(title, body) {
  return new Response(
    "<!doctype html><meta charset=utf-8>" +
      "<meta name=viewport content='width=device-width,initial-scale=1'>" +
      `<title>${title}</title>` +
      "<style>body{font:16px/1.5 system-ui;max-width:26rem;margin:8vh auto;" +
      "padding:0 1rem}input,button{font:inherit;padding:.5rem;width:100%;" +
      "box-sizing:border-box;margin:.25rem 0}button{cursor:pointer}" +
      "small{color:#666}</style>" +
      body,
    { headers: { "Content-Type": "text/html; charset=utf-8", "Cache-Control": "no-store" } },
  );
}

class Unauthorized extends Error {}

function allowed(env, username) {
  // Nicht gesetzt = für alle zu. "*" öffnet für alle.
  const list = (env.READ_ALLOWLIST || "").split(",").map((u) => u.trim().toLowerCase()).filter(Boolean);
  return list.includes("*") || list.includes(username.trim().toLowerCase());
}

const uidFor = async (username) => (await sha256Hex(username.trim().toLowerCase())).slice(0, 16);

async function sessionOf(request, env) {
  const cookie = /(?:^|;\s*)read_session=([^;]+)/.exec(request.headers.get("cookie") || "")?.[1];
  if (!cookie) return null;
  const session = await unseal(env.READ_SECRET_KEY, "session", cookie);
  return session && session.exp > now() ? session : null;
}

async function requireForm(request, env) {
  const session = await sessionOf(request, env);
  if (!session) throw new Unauthorized("sign in first");
  const form = await request.formData();
  if (form.get("csrf") !== session.csrf) throw new Unauthorized("stale form; reload the page");
  return [session, form];
}

async function requireDevice(request, storage) {
  const auth = request.headers.get("authorization") || "";
  if (!auth.startsWith("Bearer ")) throw new Unauthorized("This device is not paired.");
  const hash = await sha256Hex(auth.slice(7).trim());
  const device = await storage.get(`device:${hash}`);
  if (!device) throw new Unauthorized("This reader is not paired anymore. Pair it again from Instapaper.");
  return [device, hash];
}

async function findPairing(storage, pollToken) {
  for (const [key, pairing] of await storage.list({ prefix: "pair:" })) {
    if (pairing.pollToken === pollToken && pairing.until > now()) return [key, pairing];
  }
  return [null, null];
}

// ----------------------------------------------------------------- Seiten

async function home(request, { env }, url) {
  // ?again=1 zeigt das Formular trotz Sitzung: so holt man ein neues Token.
  if ((await sessionOf(request, env)) && url.searchParams.get("again") !== "1") return redirect("/devices", 307);
  return page(
    "Read later",
    "<h1>Read later</h1>" +
      "<p>Sign in with your Instapaper account. The password is exchanged" +
      " for an access token and never stored.</p>" +
      "<form method=post action=/login>" +
      "<input name=username placeholder='Email address or username' autocomplete=username>" +
      "<input name=password type=password placeholder='Password, if you have one' autocomplete=current-password>" +
      "<button>Sign in</button></form>",
  );
}

async function login(request, { env, storage, fetcher }) {
  const form = await request.formData();
  const username = String(form.get("username") || "").trim();
  // Weder getrimmt noch bei leer abgelehnt: Konten ohne Passwort sind erlaubt.
  const password = String(form.get("password") || "");
  const ip = request.headers.get("cf-connecting-ip") || "?";
  const key = username.toLowerCase();
  if (!(await limits.allow(storage, "login-ip", ip, 5, 300)) || !(await limits.allow(storage, "login", "all", 30, 60))) {
    return page("Slow down", "<p>Too many attempts. Wait a few minutes.</p>");
  }
  const waiting = await limits.lockedFor(storage, key);
  if (waiting > 0) {
    return page(
      "Slow down",
      `<p>Too many failed sign-ins for that account. Try again in ${Math.floor(waiting / 60) + 1} minute(s).</p>`,
    );
  }
  const refuse = async (sentence) => {
    await limits.recordFailure(storage, key);
    return page("Sign in failed", `<p>${escapeHtml(sentence)}</p><p><a href=/>Try again</a></p>`);
  };
  if (!username) return refuse("Enter your Instapaper email or username.");
  if (!allowed(env, username)) return refuse("This bridge is invitation-only and that account is not on the list.");

  const uid = await uidFor(username);
  try {
    // Der Schlüssel wird VOR dem Tausch geprüft.
    await seal(env.READ_SECRET_KEY, "probe", 0);
    const [token, secret] = await new Instapaper(env, "", "", fetcher).accessToken(username, password);
    await storage.put(`user:${uid}`, {
      credentials: await seal(env.READ_SECRET_KEY, `token:${uid}`, { token, secret }),
      lastSync: null,
    });
  } catch (e) {
    if (e instanceof ApiError) return refuse(e.message);
    console.error("login failed", e);
    if (e instanceof NotConfigured) {
      return page(
        "Not configured",
        "<p>This bridge has no Instapaper application credentials yet, so it cannot sign anyone in." +
          " Nothing about your account was stored.</p>",
      );
    }
    return page(
      "Something broke",
      "<p>The bridge hit a problem on its side; nothing about your account was stored. Try again in a minute.</p>",
    );
  }
  await limits.recordSuccess(storage, key);
  const cookie = await seal(env.READ_SECRET_KEY, "session", {
    uid,
    username,
    csrf: randomToken(16),
    exp: now() + SESSION_TTL_S,
  });
  return redirect("/devices", 303, {
    "Set-Cookie": `read_session=${cookie}; HttpOnly; Secure; SameSite=Lax; Path=/; Max-Age=${SESSION_TTL_S}`,
  });
}

async function pairPage(request, { env }) {
  const session = await sessionOf(request, env);
  if (!session) {
    return page("Pair", "<p>Sign in first, then scan the code on your reader again.</p><p><a href=/>Sign in</a></p>");
  }
  return page(
    "Pair this e-reader?",
    "<h1>Pair this e-reader?</h1>" +
      "<p>Type the code your reader is showing. Only do this for a device in your hands.</p>" +
      "<form method=post action=/api/pair/claim>" +
      `<input type=hidden name=csrf value='${escapeHtml(session.csrf)}'>` +
      "<input name=code placeholder='Code on the reader' autofocus autocomplete=off style='text-transform:uppercase'>" +
      "<button>Pair this e-reader</button></form>" +
      "<script>const c=location.hash.slice(1);if(c)document.querySelector('[name=code]').value=c;</script>",
  );
}

async function devicesPage(request, { env, storage }) {
  const session = await sessionOf(request, env);
  if (!session) return redirect("/", 307);
  const date = (s) => new Date(s * 1000).toISOString().slice(0, 10);
  let rows = "";
  for (const [key, device] of await storage.list({ prefix: "device:" })) {
    if (device.uid !== session.uid) continue;
    const seen = device.lastSeen ? date(device.lastSeen) : "never synced";
    rows +=
      `<form method=post action=/devices/revoke><li>${escapeHtml(device.name)}` +
      ` <small>paired ${date(device.created)} &middot; last seen ${seen}</small>` +
      `<input type=hidden name=csrf value='${escapeHtml(session.csrf)}'>` +
      `<input type=hidden name=token_hash value='${key.slice("device:".length)}'>` +
      "<button style='width:auto'>Unpair</button></li></form>";
  }
  return page(
    "Your readers",
    "<h1>Your readers</h1>" +
      (rows
        ? `<ul>${rows}</ul>`
        : "<p>No reader paired yet. Open Instapaper on the device and scan the code it shows.</p>") +
      "<p><small>Sync refusing on every device? <a href='/?again=1'>Reconnect your Instapaper account</a>.</small></p>" +
      "<p><small>This bridge can read your articles and archive them. It never deletes anything:" +
      " the delete endpoint is not wired up at all.</small></p>",
  );
}

async function revoke(request, { env, storage }) {
  const [session, form] = await requireForm(request, env);
  const key = `device:${form.get("token_hash")}`;
  if ((await storage.get(key))?.uid === session.uid) await storage.delete(key);
  return redirect("/devices");
}

// ----------------------------------------------------------------- Koppeln

const pairAllowed = (request, storage) =>
  limits.allow(storage, "pair-ip", request.headers.get("cf-connecting-ip") || "?", 10, 300);

const tooMany = () => json({ error: "Too many tries; wait a few minutes." }, 429);

async function pairStart(request, { storage }) {
  if (!(await pairAllowed(request, storage))) return tooMany();
  await limits.sweep(storage, ["pair:", "window:", "lock:", "job:"]);
  const code = [...crypto.getRandomValues(new Uint8Array(8))].map((b) => CODE_ALPHABET[b % 32]).join("");
  const pollToken = randomToken(24);
  await storage.put(`pair:${code}`, { pollToken, until: now() + CODE_TTL_S, uid: null });
  return json({ code, pollToken, expiresIn: CODE_TTL_S });
}

async function pairClaim(request, { env, storage }) {
  const [session, form] = await requireForm(request, env);
  const key = `pair:${String(form.get("code") || "").trim().toUpperCase()}`;
  const pairing = await storage.get(key);
  if (!pairing || pairing.until <= now() || pairing.uid) {
    return page("Not found", "<p>That code is unknown or expired. Codes last five minutes; ask the reader for a fresh one.</p>");
  }
  await storage.put(key, { ...pairing, uid: session.uid, username: session.username });
  return page(
    "Almost done",
    "<p>Now confirm on the reader: it shows who it is pairing to and asks for a button press." +
      " Nothing is stored until then.</p>",
  );
}

// Das Gerät bricht ab. Der Besitz des Tokens IST die Berechtigung.
async function pairAbandon(request, { storage }) {
  if (!(await pairAllowed(request, storage))) return tooMany();
  const body = (await request.json().catch(() => null)) || {};
  if (body.pollToken) {
    const [key] = await findPairing(storage, String(body.pollToken));
    if (key) await storage.delete(key);
  }
  if (body.deviceToken) await storage.delete(`device:${await sha256Hex(String(body.deviceToken))}`);
  return json({ ok: true });
}

async function pairPoll({ storage }, url) {
  const [key, pairing] = await findPairing(storage, url.searchParams.get("pollToken"));
  if (!pairing) return json({ error: "That code expired. Ask for a fresh one." }, 410);
  if (!pairing.uid) return json({ pending: true });
  // Einmalig: das Token entsteht erst hier und wird nie im Klartext gespeichert.
  const deviceToken = randomToken(32);
  await storage.delete(key);
  await storage.put(`device:${await sha256Hex(deviceToken)}`, {
    uid: pairing.uid,
    name: "X4 Pro",
    created: now(),
    lastSeen: null,
  });
  return json({ pending: false, deviceToken, username: pairing.username });
}

// ----------------------------------------------------------------- Sync

const activeJob = async (storage, uid) =>
  [...(await storage.list({ prefix: "job:" }))].find(
    ([, job]) => job.uid === uid && (job.status === "queued" || job.status === "running"),
  );

async function startSync(request, { storage, schedule }) {
  const [device, hash] = await requireDevice(request, storage);
  if (!(await limits.allow(storage, "sync", device.uid, 6, 300)) || !(await limits.allow(storage, "sync", "all", 60, 60))) {
    return json({ error: "Syncing a lot right now; try again in a few minutes." }, 429);
  }
  const raw = await request.text();
  if (new TextEncoder().encode(raw).length > MAX_SYNC_BODY) return json({ error: "That sync payload is too large." }, 413);
  let body;
  try {
    body = JSON.parse(raw || "{}");
  } catch {
    body = null;
  }
  const have = body?.have || [];
  const archive = body?.archive || [];
  if (!body || !Array.isArray(have) || !Array.isArray(archive)) return json({ error: "Malformed sync payload." }, 400);
  if (!(await storage.get(`user:${device.uid}`))) throw new Unauthorized("This account is not connected to Instapaper yet.");
  await storage.put(`device:${hash}`, { ...device, lastSeen: now() });

  const running = await activeJob(storage, device.uid);
  if (running) return json({ job: running[0].slice("job:".length) });
  const id = randomToken(12);
  await storage.put(`job:${id}`, { uid: device.uid, status: "queued", have, archive, until: now() + JOB_TTL_S });
  await schedule();
  return json({ job: id });
}

// Läuft im Alarm des Durable Objects, nicht in der Anfrage des Geräts.
export async function runJobs({ env, storage, fetcher }) {
  for (const [key, job] of await storage.list({ prefix: "job:" })) {
    if (job.status !== "queued" && job.status !== "running") continue;
    const done = { uid: job.uid, until: job.until };
    await storage.put(key, { ...job, status: "running" });
    try {
      const user = await storage.get(`user:${job.uid}`);
      const credentials = await unseal(env.READ_SECRET_KEY, `token:${job.uid}`, user?.credentials || "");
      if (!credentials) throw new Refused("Sign in to Instapaper again on the bridge website.");
      const client = new Instapaper(env, credentials.token, credentials.secret, fetcher);
      const summary = await syncCycle({ client, storage, uid: job.uid }, job.have, job.archive);
      // Neu lesen: während des Laufs kann sich jemand neu angemeldet haben.
      await storage.put(`user:${job.uid}`, { ...(await storage.get(`user:${job.uid}`)), lastSync: now() });
      await storage.put(key, { ...done, status: "done", summary });
    } catch (e) {
      const message =
        e instanceof Refused
          ? e.message
          : "Syncing hit a problem on the bridge. Nothing on your reader was lost; try again in a while.";
      console.error("sync job failed", e);
      await storage.put(key, { ...done, status: "error", message });
    }
  }
}

async function syncStatus(request, { storage }, url) {
  const [device] = await requireDevice(request, storage);
  const job = await storage.get(`job:${url.searchParams.get("job")}`);
  if (!job || job.uid !== device.uid) return json({ status: "error", message: RESTARTED });
  const out = { status: job.status };
  if (job.status === "done") out.summary = job.summary;
  if (job.status === "error") out.message = job.message;
  return json(out);
}

async function articleFile(request, { storage }, id, hash) {
  const [device] = await requireDevice(request, storage);
  const entry = await storage.get(textKey(device.uid, id));
  if (!entry || safeHash(entry.hash) !== safeHash(hash)) return json({ error: "That article is not on the bridge." }, 404);
  const bytes = new TextEncoder().encode(entry.text);
  return new Response(bytes, {
    headers: { "Content-Type": "text/plain; charset=utf-8", "Content-Length": String(bytes.length) },
  });
}

// ----------------------------------------------------------------- Routen

export async function handle(request, context) {
  const url = new URL(request.url);
  const route = `${request.method} ${url.pathname}`;
  try {
    switch (route) {
      case "GET /":
        return await home(request, context, url);
      case "POST /login":
        return await login(request, context);
      case "GET /pair":
        return await pairPage(request, context);
      case "GET /devices":
        return await devicesPage(request, context);
      case "POST /devices/revoke":
        return await revoke(request, context);
      case "POST /api/pair/start":
        return await pairStart(request, context);
      case "POST /api/pair/claim":
        return await pairClaim(request, context);
      case "POST /api/pair/abandon":
        return await pairAbandon(request, context);
      case "GET /api/pair/poll":
        return await pairPoll(context, url);
      case "POST /api/sync":
        return await startSync(request, context);
      case "GET /api/sync/status":
        return await syncStatus(request, context, url);
    }
    const article = /^\/api\/article\/(\d+)\/([^/]+)$/.exec(url.pathname);
    if (article && request.method === "GET") return await articleFile(request, context, Number(article[1]), article[2]);
    return json({ error: "Not found." }, 404);
  } catch (e) {
    if (e instanceof Unauthorized) return json({ error: e.message }, 401);
    console.error(route, e);
    return json({ error: "The bridge hit a problem. Try again in a minute." }, 500);
  }
}
