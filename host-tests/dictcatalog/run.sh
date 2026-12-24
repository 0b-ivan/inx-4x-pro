#!/bin/sh
# Namensregeln des Wörterbuch-Katalogs, ohne Gerät und ohne PlatformIO.
#
#   host-tests/dictcatalog/run.sh
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-dictcatalog-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I../../src test_dictcatalog.cpp -o "$BUILD_DIR/test_dictcatalog"
"$BUILD_DIR/test_dictcatalog"
