// Client für Instapapers Full API: OAuth-1.0a-Signatur und die Aufrufe.
//
// bookmarks/delete ist bewusst NICHT angebunden. Das gespeicherte Token könnte
// eine Leseliste endgültig zerstören; kein Codepfad hier kann das anfordern.

// Das dokumentierte Maximum. Einträge aus `have`, die nicht ins Fenster passen,
// kommen als Löschungen zurück.
export const LIST_LIMIT = 500;

const TIMEOUT_MS = 20000;

const FRIENDLY = {
  1040: "Instapaper is rate-limiting this bridge. Try again in a while.",
  1041: "That needs an Instapaper Premium account.",
  1042: "This bridge's Instapaper application has been suspended.",
  1241: "Instapaper no longer has that article.",
  1500: "Instapaper had a problem on its side. Try again in a while.",
  1550: "Instapaper could not produce a text version of this article.",
};

const BUSY = "Instapaper is busy right now. Try again in a while.";

export class ApiError extends Error {
  constructor(message, code = 0) {
    super(message);
    this.code = code;
  }
}

export class NotConfigured extends Error {}

export function quote(value) {
  return encodeURIComponent(String(value)).replace(/[!'()*]/g, (c) => `%${c.charCodeAt(0).toString(16).toUpperCase()}`);
}

// RFC 5849, Abschnitt 3.4.1.1. `params` ist eine Liste von Paaren; sortiert
// wird nach dem KODIERTEN Schlüssel und Wert.
export function baseString(method, url, params) {
  const encoded = params.map(([k, v]) => [quote(k), quote(v)]);
  encoded.sort(([a, x], [b, y]) => (a < b ? -1 : a > b ? 1 : x < y ? -1 : x > y ? 1 : 0));
  const joined = encoded.map(([k, v]) => `${k}=${v}`).join("&");
  return [method.toUpperCase(), quote(url), quote(joined)].join("&");
}

export async function signature(method, url, params, consumerSecret, tokenSecret) {
  const key = await crypto.subtle.importKey(
    "raw",
    new TextEncoder().encode(`${quote(consumerSecret)}&${quote(tokenSecret)}`),
    { name: "HMAC", hash: "SHA-1" },
    false,
    ["sign"],
  );
  const data = new TextEncoder().encode(baseString(method, url, params));
  return btoa(String.fromCharCode(...new Uint8Array(await crypto.subtle.sign("HMAC", key, data))));
}

export class Instapaper {
  constructor(env, token = "", tokenSecret = "", fetcher = fetch) {
    if (!env.READ_CONSUMER_KEY || !env.READ_CONSUMER_SECRET) {
      throw new NotConfigured("READ_CONSUMER_KEY/READ_CONSUMER_SECRET are unset");
    }
    this.base = (env.READ_INSTAPAPER_BASE || "https://www.instapaper.com").replace(/\/+$/, "");
    this.consumerKey = env.READ_CONSUMER_KEY;
    this.consumerSecret = env.READ_CONSUMER_SECRET;
    this.token = token;
    this.tokenSecret = tokenSecret;
    this.fetch = fetcher;
  }

  async post(path, body) {
    const url = `${this.base}${path}`;
    const fields = Object.entries(body).map(([k, v]) => [k, String(v)]);
    const oauth = [
      ["oauth_consumer_key", this.consumerKey],
      ["oauth_nonce", [...crypto.getRandomValues(new Uint8Array(16))].map((b) => b.toString(16).padStart(2, "0")).join("")],
      ["oauth_signature_method", "HMAC-SHA1"],
      ["oauth_timestamp", String(Math.floor(Date.now() / 1000))],
      ["oauth_version", "1.0"],
    ];
    if (this.token) oauth.push(["oauth_token", this.token]);
    const signed = await signature("POST", url, [...oauth, ...fields], this.consumerSecret, this.tokenSecret);
    oauth.push(["oauth_signature", signed]);
    // Nicht this.fetch(...) direkt: das globale fetch verträgt kein fremdes `this`.
    const send = this.fetch;
    return send(url, {
      method: "POST",
      redirect: "manual",
      signal: AbortSignal.timeout(TIMEOUT_MS),
      headers: {
        Authorization: `OAuth ${oauth.map(([k, v]) => `${quote(k)}="${quote(v)}"`).join(", ")}`,
        "Content-Type": "application/x-www-form-urlencoded",
        "User-Agent": "Inx read-bridge",
      },
      body: new URLSearchParams(fields).toString(),
    });
  }

  async json(path, body) {
    const response = await this.post(path, body);
    const raw = await response.text();
    if (response.status === 503 || !raw) throw new ApiError(BUSY);
    let data;
    try {
      data = JSON.parse(raw);
    } catch {
      throw new ApiError(BUSY);
    }
    if (!Array.isArray(data)) return data;
    const error = data.find((item) => item?.type === "error");
    if (error) {
      const code = Number(error.error_code) || 0;
      console.log(`instapaper error ${code}: ${error.message}`);
      throw new ApiError(FRIENDLY[code] || "Instapaper refused that request.", code);
    }
    return data;
  }

  // xAuth. Das Passwort wird weder gespeichert noch geloggt.
  async accessToken(username, password) {
    const response = await this.post("/api/1/oauth/access_token", {
      x_auth_username: username,
      x_auth_password: password,
      x_auth_mode: "client_auth",
    });
    const refused = "Instapaper did not accept that email and password.";
    if (response.status !== 200) {
      if ([400, 401, 403].includes(response.status)) throw new ApiError(refused);
      throw new ApiError("Instapaper could not be reached. Try again in a while.");
    }
    const parsed = new URLSearchParams((await response.text()).trim());
    const token = parsed.get("oauth_token");
    const secret = parsed.get("oauth_token_secret");
    if (!token || !secret) throw new ApiError(refused);
    return [token, secret];
  }

  async bookmarksList(have) {
    const body = { limit: LIST_LIMIT, folder_id: "unread" };
    if (have) body.have = have;
    const data = await this.json("/api/1/bookmarks/list", body);
    if (Array.isArray(data)) throw new ApiError("Instapaper answered the article list in a shape this bridge does not know.");
    return data;
  }

  async getText(bookmarkId) {
    const response = await this.post("/api/1/bookmarks/get_text", { bookmark_id: bookmarkId });
    const raw = await response.text();
    if (response.status === 200) return raw;
    let items = [];
    try {
      items = JSON.parse(raw);
    } catch {
      // Kein JSON: es bleibt bei der allgemeinen Meldung.
    }
    const error = Array.isArray(items) ? items.find((item) => item?.type === "error") : null;
    const code = Number(error?.error_code) || 0;
    throw new ApiError((error && FRIENDLY[code]) || "Instapaper could not send this article.", code);
  }

  // Idempotent: das Gerät darf seine Archiv-Warteschlange wiederholen.
  async archive(bookmarkId) {
    await this.json("/api/1/bookmarks/archive", { bookmark_id: bookmarkId });
  }
}

// Index des Geräts -> Instapapers `have`: id:hash:fortschritt:zeitstempel.
// Fortschritt nur mit Zeitstempel, sonst würde 0.0 den Stand am Handy löschen.
export function composeHave(entries) {
  return entries
    .map(({ id, hash, progress, progressAt }) => {
      const h = String(hash || "").trim();
      if (!h) return String(id);
      if (progress > 0 && progressAt > 0) {
        return `${id}:${h}:${Math.min(1, Math.max(0, progress)).toFixed(3)}:${progressAt}`;
      }
      return `${id}:${h}`;
    })
    .join(",");
}
