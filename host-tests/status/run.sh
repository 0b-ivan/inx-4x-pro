#!/bin/sh
# Baut und prüft StatusCore. Ohne Gerät und ohne PlatformIO.
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-status-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"

"${CXX:-c++}" -std=c++17 -O1 -Wall -Wextra -Werror \
  -I../../src/apps_local/status \
  ../../src/apps_local/status/StatusCore.cpp test_status.cpp -o "$BUILD_DIR/test_status"
"$BUILD_DIR/test_status"
