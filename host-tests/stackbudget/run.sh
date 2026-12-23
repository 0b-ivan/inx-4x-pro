#!/bin/bash
# scripts_local/stack_budget.py an einem kleinen, erfundenen Aufrufgraphen:
# ein zu tiefes onEnter() muss den Loop-Task durchfallen lassen.
#
#   host-tests/stackbudget/run.sh
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
mkdir "$TMP/build"
echo "-DCROSSPOINT_RENDER_TASK_STACK=16384" >"$TMP/platformio.ini"

node() { printf 'node: { title: "%s" label: "%s\\nx.cpp:1:1\\n%s bytes (static)" }\n' "$1" "$2" "$3"; }

graph() { # $1 = Frame von FooActivity::onEnter()
  node render "void ActivityManager::renderTaskLoop()" 48
  node input "void asyncTaskTrampoline(void*)" 64
  node loop "void loopTask(void*)" 32
  node gloop "void loop()" 32
  node am "void ActivityManager::loop()" 64
  node setup "void setup()" 9000
  printf 'edge: { sourcename: "loop" targetname: "setup" }\n'
  node tarot "static void TarotDownloadActivity::taskEntry(void*)" 64
  node r "virtual void FooActivity::render(RenderLock&&)" 100
  node l "virtual void FooActivity::loop()" 100
  node x "virtual void FooActivity::onExit()" 100
  node e "virtual void FooActivity::onEnter()" "$1"
}

check() { (cd "$TMP" && python3 "$ROOT/scripts_local/stack_budget.py" --build-dir build); }

# 9000 Bytes setup() und 9000 Bytes onEnter() laufen nie übereinander.
graph 9000 >"$TMP/build/a.ci"
check >/dev/null || { echo "stackbudget: FEHLER: kleiner Graph fällt durch" >&2; exit 1; }
graph 17000 >"$TMP/build/a.ci"
if check >/dev/null; then
  echo "stackbudget: FEHLER: zu tiefes onEnter() im Loop-Task nicht bemerkt" >&2
  exit 1
fi
if ! grep -q 'getArduinoLoopTaskStackSize(void) { return 16 \* 1024; }' \
  "$ROOT/freeink-sdk/libs/ui/FreeInkUI/src/FreeInkUI.cpp"; then
  echo "stackbudget: FEHLER: Loop-Stack in FreeInkUI geändert, TASKS mitziehen" >&2
  exit 1
fi
echo "stackbudget: ok"
