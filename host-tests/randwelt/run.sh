#!/bin/sh
# Builds and runs the Randwelt rules tests. No device and no PlatformIO:
# RandweltCore is freestanding C++17.
#
#   host-tests/randwelt/run.sh
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-randwelt-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
SRC=../../src/apps_local/randwelt
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 -I$SRC \
  test_randwelt.cpp $SRC/RandweltCore.cpp $SRC/RandweltBook.cpp -o "$BUILD_DIR/test_randwelt"
"$BUILD_DIR/test_randwelt"
