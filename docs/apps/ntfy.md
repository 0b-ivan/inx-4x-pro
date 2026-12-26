# ntfy

Zeigt Benachrichtigungen von [ntfy](https://ntfy.sh) oder einem eigenen ntfy-Server.

## Einrichten

Am Gerät „Datentransfer“ öffnen, die angezeigte Adresse im Browser aufrufen und unter
Einstellungen im Abschnitt **ntfy** eintragen:

- **Server:** leer lassen für `https://ntfy.sh`, sonst die Adresse des eigenen Servers.
  `https` wird gegen die eingebauten Wurzelzertifikate geprüft, ein selbst signiertes
  Zertifikat geht nicht. `http` ist für Server im eigenen Netz gedacht; das Token geht
  dann im Klartext über die Leitung.
- **Topics:** bis zu acht, durch Komma getrennt.
- **Token:** nur für geschützte Topics, am besten eines mit reinen Leserechten.

## Benutzen

Apps, dann **NTFY**. Die App verbindet das WLAN, holt die neuen Nachrichten und zeigt
die letzten 40. Ungelesene haben einen Punkt, Priorität 4 und 5 ein Ausrufezeichen.

## Grenzen

- Kein Push: Im Standby ist das WLAN aus, abgerufen wird nur bei geöffneter App.
- Der Server hält Nachrichten nur eine begrenzte Zeit vor (ntfy.sh: 12 Stunden).
  Was älter ist und nie abgerufen wurde, fehlt.
- Emoji, Anhänge und Aktionsknöpfe werden nicht dargestellt.
