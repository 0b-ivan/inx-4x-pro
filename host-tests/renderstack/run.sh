#!/bin/bash
# stack_budget.py rechnet mit CROSSPOINT_RENDER_TASK_STACK aus platformio.ini.
# Legt der Render-Task seinen Stack mit einer anderen Zahl an, ist das Budget
# wertlos: die CI meldete 8592 Bytes Reserve, das Gerät hatte 400.
#
#   host-tests/renderstack/run.sh
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SOURCE="$ROOT/src/activities/ActivityManager.cpp"

if ! grep -A3 '"ActivityManagerRender"' "$SOURCE" | grep -qE '^\s*CROSSPOINT_RENDER_TASK_STACK,'; then
  echo "renderstack: FEHLER: der Render-Task nutzt nicht CROSSPOINT_RENDER_TASK_STACK" >&2
  exit 1
fi
echo "renderstack: ok"
