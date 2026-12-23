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
  node tarot "static void TarotDownloadActivity::taskEntry(void*)" 64
  node r "virtual void FooActivity::render(RenderLock&&)" 100
  node l "virtual void FooActivity::loop()" 100
  node x "virtual void FooActivity::onExit()" 100
  node e "virtual void FooActivity::onEnter()" "$1"
}

check() { (cd "$TMP" && python3 "$ROOT/scripts_local/stack_budget.py" --build-dir build); }

graph 2000 >"$TMP/build/a.ci"
check >/dev/null || { echo "stackbudget: FEHLER: kleiner Graph fällt durch" >&2; exit 1; }
graph 7500 >"$TMP/build/a.ci"
if check >/dev/null; then
  echo "stackbudget: FEHLER: zu tiefes onEnter() im Loop-Task nicht bemerkt" >&2
  exit 1
fi
echo "stackbudget: ok"
