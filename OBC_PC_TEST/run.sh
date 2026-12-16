#!/bin/sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../Arduino/ESP32_SPI_MASTER/src
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
"${CXX:-c++}" -std=c++17 -pthread -Wall -Wextra -Werror -I"$src" \
    "$here/regression.cpp" "$src"/*.cpp -o "$tmp/regression"
"$tmp/regression" "$tmp/wire.bin"
test -f "$here/test_receiver.py"
OBC_D_WIRE="$tmp/wire.bin" python3 -B -m unittest discover -s "$here" -p test_receiver.py
