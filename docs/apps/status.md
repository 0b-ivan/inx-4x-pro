# Status

Zeigt am Gerät, welche eigenen Dienste laufen: je Dienst „nominal“, „Fehler“
oder „unbekannt“, Fehler zuerst. Solange die App offen ist, fragt sie jede
Minute neu ab. Im Ruhezustand passiert nichts.

## Einrichten

Am Gerät „Datentransfer“ öffnen, im Browser unter „Settings“ bei „Service
status“ je Zeile eine Adresse eintragen, höchstens 16:

```
Monitoring = https://kuma.example.org/status/main
Cloud = https://cloud.example.org/status.php
```

Gespeichert wird nach `/.crosspoint/status.json`.

## Was erkannt wird

| Adresse | Ergebnis |
| --- | --- |
| `…/status/<slug>` | Statusseite von [Uptime Kuma](https://github.com/louislam/uptime-kuma): alle Monitore darauf |
| Gatus, `/api/v1/endpoints/statuses?pageSize=1` | alle Endpunkte |
| JSON mit `{"services":[{"name":"…","ok":true}]}` | alle Einträge |
| jede andere Adresse | nominal bei HTTP 200, Fehler sonst oder bei `status: down/fail/error/unhealthy` |

Leitet eine Adresse auf einen anderen Host um, etwa auf eine Anmeldeseite,
steht „unbekannt“ da. Die App meldet sich nirgends an.

## Hinter einem Login

Steht Uptime Kuma hinter einer vorgeschalteten Anmeldung, braucht die
Statusseite eine Ausnahme, und zwar nur für `/status/<slug>` und
`/api/status-page/…`. Die übrige Oberfläche bleibt geschützt.
