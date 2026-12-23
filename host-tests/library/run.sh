#!/bin/bash
# Tests für den Bibliotheks-Worker (server/library).
set -euo pipefail
cd "$(dirname "$0")"
node --test test_library.mjs
