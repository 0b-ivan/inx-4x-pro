#!/bin/bash
# Text des Absturzberichts für den ESP32-S3 (lib/hal/PanicReport.h).
#
#   host-tests/panicreport/run.sh
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT

"${CXX:-g++}" -std=c++20 -Wall -Wextra -Werror -fsanitize=address,undefined -I"$ROOT/lib/hal" \
  "$ROOT/host-tests/panicreport/test_panicreport.cpp" -o "$OUT/test"
"$OUT/test"
echo "panicreport: ok"
