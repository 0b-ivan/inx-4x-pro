#!/usr/bin/env bash
# Sperrt den ankibridge-Container ins öffentliche Internet ein.
#
# Ohne diese Regeln erreicht er über Dockers Bridge den Host und jedes private
# Netz. Er hält AnkiWeb-Zugangsdaten und ist aus dem Internet erreichbar.
#
# Zwei Wege sind abzudecken:
#   FORWARD (über DOCKER-USER) -- Container zu anderen Netzen und Containern
#   INPUT                      -- Container zu Diensten auf dem Host selbst
#
# Antworten auf Verbindungen, die der Host aufbaut (cloudflared zum
# veröffentlichten Port), müssen durch; sonst ist der Dienst tot.
#
# Idempotent: jede Regel trägt einen Kommentar und wird vorher entfernt.
set -euo pipefail

# Das feste /24 aus compose.yaml.
SUBNET="172.31.84.0/24"
TAG="ankibridge-isolation"

PRIVATE_RANGES=(
  "10.0.0.0/8"        # RFC1918
  "172.16.0.0/12"     # RFC1918, auch alle anderen Docker-Netze
  "192.168.0.0/16"    # RFC1918
  "100.64.0.0/10"     # CGNAT und Tailscale
  "169.254.0.0/16"    # Link-local und Cloud-Metadaten
)

flush_tagged() {
  local chain="$1"
  # Nach Zeilennummer löschen, höchste zuerst, damit die Nummern gültig bleiben.
  local lines
  lines=$(iptables -L "$chain" --line-numbers -n 2>/dev/null \
          | grep -F "$TAG" | awk '{print $1}' | sort -rn || true)
  for n in $lines; do
    iptables -D "$chain" "$n"
  done
}

flush_tagged DOCKER-USER
flush_tagged INPUT

pos=1
iptables -I DOCKER-USER "$pos" -s "$SUBNET" \
  -m conntrack --ctstate ESTABLISHED,RELATED \
  -m comment --comment "$TAG" -j RETURN
pos=$((pos + 1))

for range in "${PRIVATE_RANGES[@]}"; do
  iptables -I DOCKER-USER "$pos" -s "$SUBNET" -d "$range" \
    -m comment --comment "$TAG" -j DROP
  pos=$((pos + 1))
done

# Verkehr an Adressen des Hosts landet in INPUT, nie in FORWARD: ohne diese
# Regeln wären SSH und jeder offene Port erreichbar.
iptables -I INPUT 1 -s "$SUBNET" -m comment --comment "$TAG" -j DROP
iptables -I INPUT 1 -s "$SUBNET" -m conntrack --ctstate ESTABLISHED,RELATED \
  -m comment --comment "$TAG" -j ACCEPT

echo "ankibridge ist abgeschottet: $SUBNET"
iptables -L DOCKER-USER -n --line-numbers | grep -F "$TAG" || true
iptables -L INPUT -n --line-numbers | grep -F "$TAG" || true
