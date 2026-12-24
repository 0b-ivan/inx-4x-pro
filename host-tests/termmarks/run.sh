#!/bin/sh
# Fachbegriffe im Text erkennen, ohne Gerät und ohne PlatformIO.
#
#   host-tests/termmarks/run.sh
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-termmarks-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I../../src test_termmarks.cpp -o "$BUILD_DIR/test_termmarks"
"$BUILD_DIR/test_termmarks"
