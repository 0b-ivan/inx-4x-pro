// Der Cloudflare Worker vor der statischen Seite. Er läuft nur für die Pfade
// aus `run_worker_first` in wrangler.jsonc, alles andere liefert Cloudflare
// direkt aus.
//
// 1. GET /api/firmware?device=x4pro&tag=v1.8.0
//    Reicht ein Release-Image von GitHub same-origin durch. Die Seite darf
//    Release-Assets nicht selbst laden: GitHub sendet dafür keinen
//    Access-Control-Allow-Origin-Header.
//
//    Den Tag liefert der Browser, weil die GitHub-API pro IP limitiert ist und
//    alle Besucher sich sonst die Adressen des Workers teilen würden. Deshalb
//    wird er geprüft, bevor er in eine URL wandert.
//
// 2. Die bereits mit brotli gepackten Dateien (tools_local/site/precompress.py)
//    bekommen `encodeBody: "manual"`, damit Cloudflare sie nicht ein zweites
//    Mal komprimiert.

const REPO = "0b-ivan/inx-4x-pro";

// Muss zu den Artefaktnamen in .github/workflows/crossplay-release.yml passen;
// host-tests/release prüft das.
const DEVICES = {
  x4pro: "crossplay-{tag}-x4pro-full.bin",
};

const TAG = /^v\d{1,3}\.\d{1,3}\.\d{1,3}$/;

function fail(status, error) {
  return Response.json({ error }, { status });
}

async function firmware(url) {
  const device = url.searchParams.get("device") || "";
  const tag = url.searchParams.get("tag") || "";

  const template = Object.hasOwn(DEVICES, device) ? DEVICES[device] : null;
  if (!template) return fail(400, "Unknown device. Use x4pro.");
  if (!TAG.test(tag)) return fail(400, "Malformed release tag.");

  const name = template.replace("{tag}", tag);
  const source = `https://github.com/${REPO}/releases/download/${tag}/${name}`;

  let upstream;
  try {
    upstream = await fetch(source, { redirect: "follow" });
  } catch (err) {
    return fail(502, `Could not reach GitHub: ${err.message}`);
  }
  if (!upstream.ok) {
    // 404 heißt: dieses Release hat kein Image für das Gerät.
    return fail(
      upstream.status === 404 ? 404 : 502,
      `GitHub returned ${upstream.status} for ${name}.`,
    );
  }

  const headers = new Headers({
    "Content-Type": "application/octet-stream",
    "Content-Disposition": `attachment; filename="${name}"`,
    "Cache-Control": "no-store",
    "X-Content-Type-Options": "nosniff",
    "X-Firmware-Name": name,
  });
  // Der Client vergleicht damit die empfangenen Bytes und flasht kein
  // abgeschnittenes Image.
  const size = upstream.headers.get("content-length");
  if (size) headers.set("X-Firmware-Size", size);
  return new Response(upstream.body, { headers });
}

export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    if (url.pathname === "/api/firmware") return firmware(url);

    const asset = await env.ASSETS.fetch(request);
    if (!asset.headers.has("Content-Encoding")) return asset;
    return new Response(asset.body, {
      status: asset.status,
      headers: asset.headers,
      encodeBody: "manual",
    });
  },
};
