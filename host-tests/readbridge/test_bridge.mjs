// Der ganze Ablauf gegen eine Speicher- und Instapaper-Attrappe.
import assert from "node:assert/strict";
import test from "node:test";

import { handle, runJobs } from "../../server/read-bridge/src/app.js";
import { MAX_ARCHIVE_PER_SYNC, MAX_FETCH_PER_SYNC } from "../../server/read-bridge/src/engine.js";

console.log = console.error = () => {};

function memory() {
  const map = new Map();
  return {
    map,
    async get(key) {
      return structuredClone(map.get(key));
    },
    async put(key, value) {
      map.set(key, structuredClone(value));
    },
    async delete(key) {
      return map.delete(key);
    },
    async list({ prefix }) {
      return new Map([...map].filter(([k]) => k.startsWith(prefix)).map(([k, v]) => [k, structuredClone(v)]));
    },
  };
}

function instapaper(count) {
  const state = { calls: [], archived: [] };
  const bookmarks = Array.from({ length: count }, (_, i) => ({
    type: "bookmark",
    bookmark_id: 100 + i,
    hash: `h${i}`,
    url: `https://www.example.com/${i}`,
    title: `It\u2019s ${i}`,
    time: 1,
  }));
  state.fetcher = async (url, init) => {
    const path = new URL(url).pathname;
    const body = new URLSearchParams(init.body);
    state.calls.push(path);
    assert.match(init.headers.Authorization, /^OAuth .*oauth_signature="/);
    if (path.endsWith("access_token")) {
      return body.get("x_auth_password") === "pw"
        ? new Response("oauth_token=t&oauth_token_secret=s")
        : new Response("no", { status: 401 });
    }
    if (path.endsWith("list")) return Response.json({ bookmarks, delete_ids: [] });
    if (path.endsWith("archive")) {
      state.archived.push(Number(body.get("bookmark_id")));
      return Response.json([]);
    }
    return new Response(`<p>${"The quick brown fox jumps over the lazy dog. ".repeat(5)}</p>`);
  };
  return state;
}

function setup(count = 2) {
  const storage = memory();
  const remote = instapaper(count);
  const env = {
    READ_SECRET_KEY: "k".repeat(32),
    READ_ALLOWLIST: "me@example.com",
    READ_CONSUMER_KEY: "ck",
    READ_CONSUMER_SECRET: "cs",
  };
  const context = { env, storage, fetcher: remote.fetcher, schedule: async () => {} };
  const call = (path, { method = "GET", form, json, headers = {} } = {}) =>
    handle(
      new Request(`https://bridge.test${path}`, {
        method,
        headers,
        body: form ? new URLSearchParams(form) : json ? JSON.stringify(json) : undefined,
      }),
      context,
    );
  return { storage, remote, env, context, call };
}

async function paired(world) {
  const login = await world.call("/login", { method: "POST", form: { username: "me@example.com", password: "pw" } });
  assert.equal(login.status, 303);
  const cookie = login.headers.get("set-cookie").split(";")[0];
  const csrf = (await (await world.call("/pair", { headers: { cookie } })).text()).match(/name=csrf value='([^']+)'/)[1];
  const pair = await (await world.call("/api/pair/start", { method: "POST" })).json();
  const poll = () => world.call(`/api/pair/poll?pollToken=${pair.pollToken}`);
  assert.equal((await (await poll()).json()).pending, true);
  await world.call("/api/pair/claim", { method: "POST", headers: { cookie }, form: { code: pair.code, csrf } });
  const { deviceToken } = await (await poll()).json();
  assert.equal((await poll()).status, 410);
  return { cookie, csrf, device: { Authorization: `Bearer ${deviceToken}` }, deviceToken };
}

async function sync(world, device, body = {}) {
  const started = await (await world.call("/api/sync", { method: "POST", headers: device, json: body })).json();
  await runJobs(world.context);
  return (await world.call(`/api/sync/status?job=${started.job}`, { headers: device })).json();
}

test("Koppeln, Syncen, Herunterladen, Entkoppeln", async () => {
  const world = setup();
  const me = await paired(world);
  const result = await sync(world, me.device);
  assert.equal(result.status, "done");
  const [first] = result.summary.articles;
  assert.equal(first.title, "It's 0");
  const file = await world.call(`/api/article/${first.id}/${first.hash}`, { headers: me.device });
  assert.equal((await file.arrayBuffer()).byteLength, first.bytes);
  assert.equal((await world.call(`/api/article/${first.id}/falsch`, { headers: me.device })).status, 404);

  // Weder Token noch Passwort stehen im Klartext im Speicher.
  const dump = JSON.stringify([...world.storage.map]);
  assert.ok(!dump.includes(me.deviceToken) && !dump.includes('"secret"') && !dump.includes('"pw"'));

  const page = await (await world.call("/devices", { headers: { cookie: me.cookie } })).text();
  const token_hash = page.match(/name=token_hash value='([^']+)'/)[1];
  await world.call("/devices/revoke", { method: "POST", headers: { cookie: me.cookie }, form: { csrf: me.csrf, token_hash } });
  assert.equal((await world.call("/api/sync", { method: "POST", headers: me.device, json: {} })).status, 401);
});

test("ein Sync bleibt unter 50 ausgehenden Anfragen", async () => {
  const world = setup(60);
  const me = await paired(world);
  world.remote.calls.length = 0;
  const result = await sync(world, me.device, { archive: Array.from({ length: 40 }, (_, i) => 500 + i) });
  assert.equal(world.remote.archived.length, MAX_ARCHIVE_PER_SYNC);
  assert.equal(result.summary.archived.length, MAX_ARCHIVE_PER_SYNC);
  assert.equal(result.summary.articles.length, MAX_FETCH_PER_SYNC);
  assert.equal(result.summary.withheld, 60 - MAX_FETCH_PER_SYNC);
  assert.ok(world.remote.calls.length <= 50);
});

test("Ablehnungen: Allowlist, Sperre, fehlender Schlüssel, falsches CSRF", async () => {
  const world = setup();
  const attempt = async (username, password, ip) =>
    (await world.call("/login", { method: "POST", form: { username, password }, headers: { "cf-connecting-ip": ip } })).text();
  assert.match(await attempt("fremd@example.com", "x", "1"), /invitation-only/);
  for (let i = 0; i < 3; i++) assert.match(await attempt("me@example.com", "falsch", "2"), /did not accept/);
  assert.match(await attempt("me@example.com", "pw", "3"), /Try again in/);
  assert.equal((await world.call("/api/pair/claim", { method: "POST", form: { code: "X" } })).status, 401);

  const open = setup();
  open.env.READ_SECRET_KEY = "";
  const page = await (await open.call("/login", { method: "POST", form: { username: "me@example.com", password: "pw" } })).text();
  assert.match(page, /Something broke/);
  assert.equal(open.remote.calls.length, 0);
});

test("Gerätename und Fehlertexte landen escaped in der Seite", async () => {
  const world = setup();
  const me = await paired(world);
  const [key, device] = [...(await world.storage.list({ prefix: "device:" }))][0];
  await world.storage.put(key, { ...device, name: "<img>" });
  const page = await (await world.call("/devices", { headers: { cookie: me.cookie } })).text();
  assert.ok(!page.includes("<img>"));
});
