#!/bin/sh
# Baut und prüft NtfyCore. Ohne Gerät und ohne PlatformIO.
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-ntfy-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"

"${CXX:-c++}" -std=c++20 -O1 -Wall -Wextra -Werror -Wno-missing-field-initializers \
  -I../../src/apps_local/ntfy \
  ../../src/apps_local/ntfy/NtfyCore.cpp test_ntfy.cpp -o "$BUILD_DIR/test_ntfy"
"$BUILD_DIR/test_ntfy"
