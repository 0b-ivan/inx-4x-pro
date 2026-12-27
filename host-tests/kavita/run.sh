#!/bin/sh
# Prüft die gerätefreien Teile des Buchladens (Adressen, Anfragen, Texte).
#
#   host-tests/kavita/run.sh
set -e
cd "$(dirname "$0")"
BUILD_DIR="${TMPDIR:-/tmp}/$(basename "${CXX:-c++}")-kavita-tests-$(cd ../.. && pwd | cksum | cut -d" " -f1)"
mkdir -p "$BUILD_DIR"
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -O2 test_kavita.cpp ../../src/store/KavitaText.cpp -o "$BUILD_DIR/test_kavita"
"$BUILD_DIR/test_kavita"
