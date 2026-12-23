// Ein einziges Durable Object hält den ganzen Zustand. Damit laufen alle
// Anfragen nacheinander durch eine Instanz, und der Sync läuft in dessen Alarm.

import { DurableObject } from "cloudflare:workers";

import { handle, runJobs } from "./app.js";

const MAX_BODY = 512 * 1024;

export class ReadBridge extends DurableObject {
  fetch(request) {
    return handle(request, {
      env: this.env,
      storage: this.ctx.storage,
      schedule: () => this.ctx.storage.setAlarm(Date.now()),
    });
  }

  async alarm() {
    await runJobs({ env: this.env, storage: this.ctx.storage });
  }
}

export default {
  async fetch(request, env) {
    if (new URL(request.url).pathname === "/healthz") return Response.json({ ok: true });
    let forwarded = request;
    if (request.method === "POST") {
      // Den Rumpf vorab lesen: lehnt das Objekt ab, ohne ihn anzufassen,
      // bricht die Laufzeit sonst mit einem Stream-Fehler ab.
      if (Number(request.headers.get("content-length")) > MAX_BODY) {
        return Response.json({ error: "That sync payload is too large." }, { status: 413 });
      }
      forwarded = new Request(request, { body: await request.arrayBuffer() });
    }
    return env.BRIDGE.get(env.BRIDGE.idFromName("bridge")).fetch(forwarded);
  },
};
