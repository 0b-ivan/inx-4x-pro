#!/usr/bin/env bash
# Prüft nach jedem Deploy die Abschottung. Läuft auf dem Server:
#
#   ssh root@SERVER 'bash -s' < scripts/isolation_test.sh
#
# Jede Probe ins Private muss in einen TIMEOUT laufen. Auch eine Ablehnung ist
# ein Bruch: die Firewall verwirft, jede Antwort heißt, das Paket kam durch.
set -uo pipefail

fail=0

probe() {
  local label="$1" host="$2" port="$3"
  docker exec ankibridge python -c "
import socket, sys
s = socket.socket()
s.settimeout(3)
try:
    s.connect(('$host', $port))
except TimeoutError:
    sys.exit(0)   # verworfen: Sperre hält
except OSError:
    sys.exit(2)   # abgelehnt: etwas hat geantwortet
sys.exit(1)       # verbunden
"
  local rc=$?
  case $rc in
    0) echo "ok   $label ($host:$port) Timeout" ;;
    1) echo "FAIL $label ($host:$port) nimmt die Verbindung an"; fail=1 ;;
    2) echo "FAIL $label ($host:$port) antwortet statt zu verwerfen"; fail=1 ;;
    *) echo "FAIL docker exec endete mit $rc; läuft der Container ankibridge?"; fail=1 ;;
  esac
}

host_ip="$(hostname -I | awk '{print $1}')"

probe "SSH über das Bridge-Gateway" 172.31.84.1 22
probe "SSH über docker0" 172.17.0.1 22
probe "SSH über die Server-Adresse" "$host_ip" 22
probe "Cloud-Metadaten" 169.254.169.254 80

# DNS und ausgehendes HTTPS müssen gehen, sonst ist der Sync tot.
if docker exec ankibridge python -c \
    "import socket; socket.getaddrinfo('ankiweb.net', 443)"; then
  echo "ok   DNS löst ankiweb.net auf"
else
  echo "FAIL DNS funktioniert nicht"; fail=1
fi

if docker exec ankibridge python -c "
import urllib.request, urllib.error
req = urllib.request.Request('https://ankiweb.net', method='HEAD')
try:
    urllib.request.urlopen(req, timeout=10)
except urllib.error.HTTPError:
    pass   # jeder HTTP-Status beweist die Verbindung
"; then
  echo "ok   HTTPS HEAD to ankiweb.net"
else
  echo "FAIL kein HTTPS zu ankiweb.net"; fail=1
fi

exit $fail
