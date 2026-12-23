// Versiegeln mit AES-GCM; der Schlüssel entsteht aus READ_SECRET_KEY.

const encoder = new TextEncoder();

function toBase64(bytes) {
  return btoa(String.fromCharCode(...bytes)).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
}

function fromBase64(text) {
  return Uint8Array.from(atob(text.replace(/-/g, "+").replace(/_/g, "/")), (c) => c.charCodeAt(0));
}

async function aesKey(secret) {
  // Ohne starken Schlüssel wird nichts gespeichert.
  if (!secret || secret.length < 32) throw new Error("READ_SECRET_KEY is unset or shorter than 32 characters");
  const digest = await crypto.subtle.digest("SHA-256", encoder.encode(secret));
  return crypto.subtle.importKey("raw", digest, "AES-GCM", false, ["encrypt", "decrypt"]);
}

// `purpose` bindet den Text an seine Verwendung: ein Cookie öffnet kein Token.
export async function seal(secret, purpose, data) {
  const iv = crypto.getRandomValues(new Uint8Array(12));
  const cipher = await crypto.subtle.encrypt(
    { name: "AES-GCM", iv, additionalData: encoder.encode(purpose) },
    await aesKey(secret),
    encoder.encode(JSON.stringify(data)),
  );
  return toBase64(new Uint8Array([...iv, ...new Uint8Array(cipher)]));
}

export async function unseal(secret, purpose, sealed) {
  const key = await aesKey(secret);
  try {
    const bytes = fromBase64(sealed);
    const plain = await crypto.subtle.decrypt(
      { name: "AES-GCM", iv: bytes.slice(0, 12), additionalData: encoder.encode(purpose) },
      key,
      bytes.slice(12),
    );
    return JSON.parse(new TextDecoder().decode(plain));
  } catch {
    return null;
  }
}

export function randomToken(length) {
  return toBase64(crypto.getRandomValues(new Uint8Array(length)));
}

export async function sha256Hex(text) {
  const digest = await crypto.subtle.digest("SHA-256", encoder.encode(text));
  return [...new Uint8Array(digest)].map((b) => b.toString(16).padStart(2, "0")).join("");
}
