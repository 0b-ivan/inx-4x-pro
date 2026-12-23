#!/bin/bash
# HTTPS muss Kette UND Hostnamen prüfen, und keine Verbindung darf die Prüfung
# abschalten. Baut wolfSSL in der Version und Konfiguration des Geräts und prüft
# SecureClient gegen einen lokalen openssl-Server.
#
# Das wolfSSL von Ubuntu (5.6.6) taugt dafür nicht: es nimmt trotz
# wolfSSL_check_domain_name jeden Hostnamen an.
#
#   host-tests/tls/run.sh
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
SDK="$ROOT/freeink-sdk/libs/network/SecureNet"
TMP="$(mktemp -d)"
SERVER_PID=""
trap '[ -n "$SERVER_PID" ] && kill "$SERVER_PID" 2>/dev/null; rm -rf "$TMP"' EXIT

fail() { echo "tls: FEHLER: $*" >&2; exit 1; }

# setInsecure() ist nur als Diagnoseprobe in Entwickler-Builds erlaubt.
if grep -rnE '^[^/]*\bsetInsecure\(\)' "$ROOT/src" "$ROOT/lib" | grep -v 'probe\.setInsecure()'; then
  fail "Verbindung ohne Zertifikatsprüfung"
fi

VERSION="$(sed -nE 's|.*wolfssl/Arduino-wolfSSL @ ([0-9.]+).*|\1|p' "$ROOT/platformio.ini" | head -1)"
[ -n "$VERSION" ] || fail "wolfSSL-Version nicht in platformio.ini gefunden"

CACHE="$ROOT/.pio/host-wolfssl-$VERSION"
if [ ! -d "$CACHE/src" ]; then
  mkdir -p "$ROOT/.pio"
  git clone -q --depth 1 --branch "$VERSION" https://github.com/wolfSSL/Arduino-wolfSSL.git "$CACHE"
fi

# Dieselben Schalter wie im Geräte-Build (ohne die ESP-spezifischen).
FLAGS="$(grep -oE '^ *-D(WOLFSSL|HAVE)_[A-Z0-9_]+' "$ROOT/platformio.ini" | grep -v OPTIONS_H | sort -u | tr -d ' ' | tr '\n' ' ')"
cp -r "$CACHE/src" "$TMP/wolf"
# Dieselben Ergänzungen an user_settings.h, die scripts/patch_wolfssl.py im Build macht.
python3 - "$ROOT/scripts/patch_wolfssl.py" "$TMP/wolf/user_settings.h" <<'PY'
import sys
script = open(sys.argv[1], encoding="utf-8").read()
overrides = script.split('OVERRIDES = f"""', 1)[1].split('"""', 1)[0].replace("{MARKER}", "")
with open(sys.argv[2], "a", encoding="utf-8") as settings:
    settings.write(overrides)
PY

mkdir "$TMP/obj"
# shellcheck disable=SC2086
printf '%s\n' "$TMP"/wolf/src/{internal,ssl,tls,tls13,keys,wolfio}.c "$TMP"/wolf/wolfcrypt/src/*.c |
  xargs -P "$(nproc)" -I{} sh -c '"${CC:-gcc}" -O1 -w '"$FLAGS"' -I"'"$TMP"'/wolf" -I"'"$TMP"'/wolf/wolfssl" -c "{}" -o "'"$TMP"'/obj/$(basename "{}" .c).o"'
ar rcs "$TMP/libwolf.a" "$TMP"/obj/*.o

# shellcheck disable=SC2086
"${CXX:-g++}" -std=gnu++2a -Wno-cpp -DFREEINK_NET_WOLFSSL=1 $FLAGS \
  -I"$TMP/wolf" -I"$HERE/stubs" -I"$SDK/include" -I"$ROOT/lib/TlsRoots" \
  "$HERE/test_tls.cpp" "$SDK/src/SecureClient.cpp" "$TMP/libwolf.a" -lm -o "$TMP/test_tls"

"$TMP/test_tls" roots
"$TMP/test_tls" redirect

cd "$TMP"
make_ca() {
  openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj "/CN=$1" -keyout "$1.key" -out "$1.pem" \
    -addext "basicConstraints=critical,CA:TRUE" 2>/dev/null
}
make_ca testca
make_ca otherca
openssl req -newkey rsa:2048 -nodes -subj "/CN=books.test" -keyout srv.key -out srv.csr 2>/dev/null
openssl x509 -req -in srv.csr -CA testca.pem -CAkey testca.key -CAcreateserial -days 2 -out srv.pem \
  -extfile <(printf 'subjectAltName=DNS:books.test,IP:127.0.0.1') 2>/dev/null

PORT=$((20000 + RANDOM % 20000))
openssl s_server -accept "127.0.0.1:$PORT" -cert srv.pem -key srv.key -www -quiet >/dev/null 2>&1 &
SERVER_PID=$!
sleep 1

"$TMP/test_tls" connect "$PORT" books.test testca.pem || fail "richtiger Hostname abgelehnt"
"$TMP/test_tls" connect "$PORT" 127.0.0.1 testca.pem || fail "IP aus dem Zertifikat abgelehnt"
if "$TMP/test_tls" connect "$PORT" evil.test testca.pem; then fail "falscher Hostname angenommen"; fi
if "$TMP/test_tls" connect "$PORT" 127.0.0.2 testca.pem; then fail "falsche IP angenommen"; fi
if "$TMP/test_tls" connect "$PORT" books.test otherca.pem; then fail "fremde CA angenommen"; fi

echo "tls: ok"
