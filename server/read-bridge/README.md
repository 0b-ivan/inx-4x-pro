# Instapaper-Bridge

Cloudflare Worker für die Instapaper-App des Geräts. Er tauscht dein Passwort
einmalig gegen ein Instapaper-Token, fragt ab, was sich geändert hat, wandelt
die Artikel in den flachen Text um, den das Display zeichnet, und liefert sie
ans Gerät. Entwurf und Begründungen: `docs/apps/instapaper-plan.md`.

- Ein einziges Durable Object (SQLite) hält Konto, Geräte und Textcache. Der
  Sync läuft in dessen Alarm. Das geht mit Workers Free.
- Es gibt keinen Spiegel der Leseliste.
- `bookmarks/delete` ist nirgends angebunden.
- Gespeichert wird das Token (AES-GCM), nie das Passwort.

## Einrichten

Du brauchst einen eigenen Instapaper-API-Schlüssel (OAuth Consumer Token von
instapaper.com). Er gilt sofort für dein eigenes Konto; für andere muss
Instapaper die Anwendung erst freigeben.

```sh
cd server/read-bridge
npx wrangler deploy
openssl rand -base64 48 | npx wrangler secret put READ_SECRET_KEY
npx wrangler secret put READ_CONSUMER_KEY
npx wrangler secret put READ_CONSUMER_SECRET
npx wrangler secret put READ_ALLOWLIST   # deine Instapaper-Adresse
```

`READ_ALLOWLIST` ist ohne Wert für alle zu. `*` öffnet für jeden; lass es bei
deiner Adresse, sonst verwahrst du fremde Tokens.

Die Firmware zeigt noch auf den alten Server (`kBridgeHost` in
`src/apps_local/instapaper/InstapaperSync.h`). Der muss nach dem Deployment auf
deine Adresse geändert werden.

## Grenzen

Workers Free erlaubt 50 ausgehende Anfragen je Sync. Deshalb kommen höchstens
25 neue Artikel und 20 Archivierungen pro Durchlauf an; der Rest folgt beim
nächsten.

## Test

```sh
bash host-tests/readbridge/run.sh
```
