#!/usr/bin/env bash
# Bringt ankibridge auf einen Server:  ./scripts/deploy.sh root@SERVER
#
# Das Dockerfile kopiert bridge/, tools_local/ und lib/ aus seinem Kontext, der
# Konverter liegt aber im Repo-Wurzelverzeichnis. Deshalb wird hier zuerst ein
# passender Kontext zusammengestellt.
set -euo pipefail

TARGET="${1:?Aufruf: deploy.sh BENUTZER@SERVER}"

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
SRC="$REPO_ROOT/server/study-bridge"
STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT

# Das Dienstverzeichnis ohne lokalen Kram.
rsync -a --exclude .venv --exclude data --exclude .env \
  --exclude __pycache__ "$SRC/" "$STAGE/"

# Der Konverter, so wie das Dockerfile ihn erwartet.
mkdir -p "$STAGE/tools_local"
rsync -a --exclude __pycache__ \
  "$REPO_ROOT/tools_local/study/" "$STAGE/tools_local/study/"

# make_fonts.py ruft den Font-Konverter des Repos auf.
mkdir -p "$STAGE/lib/EpdFont/scripts"
rsync -a "$REPO_ROOT/lib/EpdFont/scripts/fontconvert_sdcard.py" \
  "$REPO_ROOT/lib/EpdFont/scripts/cpfont_version.py" \
  "$STAGE/lib/EpdFont/scripts/"

# Die beiden --exclude sind wichtig: .env und data/ gibt es nur auf dem Server,
# --delete würde sie sonst löschen.
rsync -a --delete --exclude .env --exclude data/ \
  "$STAGE/" "$TARGET:/srv/ankibridge/"

# Das Datenverzeichnis muss vor dem ersten Start der uid des Containers
# gehören, sonst legt Docker es als root an.
ssh "$TARGET" 'mkdir -p /srv/ankibridge/data \
  && docker run --rm -v /srv/ankibridge/data:/data alpine chown 10002:10002 /data'
if ! ssh "$TARGET" 'test -f /srv/ankibridge/.env'; then
  echo "Dateien liegen auf dem Server. Jetzt /srv/ankibridge/.env anlegen (siehe README) und erneut ausführen."
  exit 0
fi
ssh "$TARGET" 'cd /srv/ankibridge && docker compose up -d --build'
