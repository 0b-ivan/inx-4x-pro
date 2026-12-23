# Ankibridge

Synchronisiert deine AnkiWeb-Sammlung für die Study-App: Der Dienst (FastAPI,
`bridge.app:app`) holt die Sammlung mit der `anki`-Bibliothek, wandelt sie mit
dem Konverter aus `tools_local/study` um und liefert sie ans Gerät. Er speichert
AnkiWeb-Zugangsdaten (verschlüsselt) und Sammlungen, und nur Namen aus
`BRIDGE_ALLOWLIST` werden bedient.

Die Firmware spricht mit `anki.obivan.org` (`kBridgeHost` in
`src/apps_local/study/StudySync.h`). Wer selbst betreibt, ändert diese Zeile.

## Voraussetzungen

- Server mit Docker und Compose, `rsync` und rund 2 GB freiem RAM
- ein Cloudflare Tunnel, dessen `cloudflared` auf dem Host läuft

## Einrichten

1. `./scripts/deploy.sh root@SERVER` kopiert die Dateien nach `/srv/ankibridge`.
2. Auf dem Server:

   ```sh
   cd /srv/ankibridge
   cp .env.example .env && chmod 600 .env
   nano .env        # Schlüssel und erlaubte Benutzernamen eintragen
   cp scripts/ankibridge-firewall.service /etc/systemd/system/
   chmod +x scripts/firewall.sh
   systemctl daemon-reload && systemctl enable --now ankibridge-firewall
   ```

3. Noch einmal `./scripts/deploy.sh root@SERVER`: baut und startet den Container.
4. Im Tunnel eine öffentliche Adresse anlegen: `anki.obivan.org` zeigt auf
   `http://localhost:8790`.
5. Abschottung prüfen:

   ```sh
   ssh root@SERVER 'bash -s' < scripts/isolation_test.sh
   ```

   Das nach **jedem** Deploy wiederholen. Jede Probe ins Private muss in einen
   Timeout laufen, AnkiWeb muss erreichbar sein.

## Betrieb

```sh
docker compose logs -f     # Syncs und Fehler
docker compose stop        # Notaus
```

Gesichert werden muss `/srv/ankibridge/data` **und** `BRIDGE_FERNET_KEY`: ohne
den Schlüssel sind die gespeicherten Zugangsdaten wertlos. Eine automatische
Sicherung ist nicht eingerichtet.
