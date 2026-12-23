# Eigene Bibliothek (OPDS)

Ein Cloudflare Worker, der deine EPUBs aus einem R2-Bucket als OPDS-Katalog
anbietet. Die App **Get Books** auf dem Gerät kann darin blättern, suchen und
herunterladen. Jeder betreibt seinen eigenen Worker; die Firmware enthält keine
Adresse und kein Passwort.

## Einrichten

```sh
cd server/library
npx wrangler r2 bucket create inx-library
npx wrangler deploy
npx wrangler secret put LIBRARY_USER
npx wrangler secret put LIBRARY_PASSWORD
```

Solange eines der beiden Secrets fehlt, antwortet der Worker mit 503. Nimm ein
langes, zufälliges Passwort: Der Worker begrenzt Fehlversuche nicht.

## Bücher hochladen

Der Dateiname bestimmt Autor und Titel: `Autor - Titel.epub`.

```sh
npx wrangler r2 object put "inx-library/Franz Kafka - Der Process.epub" \
  --file "Der Process.epub" --remote
```

Alternativ über das R2-Dashboard. Gesucht wird im Dateinamen und in
Ordnernamen, ohne Groß-/Kleinschreibung und Akzente.

## Auf dem Gerät eintragen

Datei `/opds-seed.json` in das Wurzelverzeichnis der SD-Karte legen und das
Gerät neu starten. Die Datei wird nach dem Import gelöscht.

```json
{
  "servers": [
    {
      "name": "Meine Bibliothek",
      "url": "https://inx-library.<subdomain>.workers.dev/opds",
      "username": "...",
      "password": "..."
    }
  ]
}
```

## Einschränkung

Die Firmware prüft beim OPDS-Abruf derzeit das TLS-Zertifikat nicht
(`setInsecure()` in `src/network/HttpDownloader.cpp`). Wer sich aktiv in die
Verbindung setzt, etwa in einem fremden WLAN, kann das Passwort mitlesen.
Verwende es nirgends sonst.

## Test

```sh
bash host-tests/library/run.sh
```
