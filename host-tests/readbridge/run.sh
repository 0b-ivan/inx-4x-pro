#!/bin/bash
# Tests für die Instapaper-Bridge (server/read-bridge).
set -euo pipefail
cd "$(dirname "$0")"
node --test test_rules.mjs test_bridge.mjs
