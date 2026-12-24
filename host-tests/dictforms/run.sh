#!/bin/sh
# Wortformen der Wörterbuchsuche, ohne Gerät und ohne PlatformIO.
#
#   host-tests/dictforms/run.sh
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-dictforms-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/util
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I$SRC test_dictforms.cpp $SRC/DictForms.cpp -o "$BUILD_DIR/test_dictforms"
"$BUILD_DIR/test_dictforms"
