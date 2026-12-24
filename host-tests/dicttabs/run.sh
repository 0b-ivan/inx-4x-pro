#!/bin/sh
# Reiter im Nachschlage-Fenster, ohne Gerät und ohne PlatformIO.
#
#   host-tests/dicttabs/run.sh
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-dicttabs-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I../../src test_dicttabs.cpp -o "$BUILD_DIR/test_dicttabs"
"$BUILD_DIR/test_dicttabs"
