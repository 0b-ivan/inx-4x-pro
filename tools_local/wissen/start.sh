#!/bin/sh
# Richtet beim ersten Lauf eine eigene Python-Umgebung ein und startet den Prototyp.
# Aufruf: ./start.sh <Ordner mit EPUBs> [weitere Optionen für verweise.py]
set -eu
hier=$(cd "$(dirname "$0")" && pwd)
if [ ! -x "$hier/.venv/bin/python" ] || ! "$hier/.venv/bin/python" -c 'import sentence_transformers' 2>/dev/null; then
  python3 -m venv "$hier/.venv"
  "$hier/.venv/bin/pip" install -r "$hier/requirements.txt"
fi
case "${1:-}" in
  suche | lexikon)
    befehl=$1
    shift
    exec "$hier/.venv/bin/python" "$hier/$befehl.py" "$@"
    ;;
esac
exec "$hier/.venv/bin/python" "$hier/verweise.py" "$@"
