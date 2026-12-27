#!/bin/sh
# Protokollkern des S&F-Clients, ohne Gerät und ohne PlatformIO.
#
#   host-tests/shakes/run.sh
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-shakes-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/shakes

"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Werror \
  "$SRC/ShakesCore.cpp" "$SRC/ShakesPages.cpp" "$SRC/ShakesJson.cpp" "$SRC/ShakesDevice.cpp" "$SRC/ShakesGear.cpp" "$SRC/ShakesFight.cpp" test_core.cpp -o "$BUILD_DIR/test_core"

"$BUILD_DIR/test_core"
