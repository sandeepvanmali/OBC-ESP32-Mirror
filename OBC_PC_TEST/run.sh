#!/bin/sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
src=$here/../Arduino/ESP32_SPI_MASTER/src
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
build() {
    "${CXX:-c++}" -std=c++17 -pthread -Wall -Wextra -Werror -I"$src" "$@"
}
test -f "$here/test_receiver.py"
for led in 0 1; do
    echo "Regression with OBC_LEDS=$led"
    build -DOBC_LEDS="$led" "$here/regression.cpp" "$src"/*.cpp -o "$tmp/regression"
    "$tmp/regression" "$tmp/wire-$led.bin"
    OBC_D_WIRE="$tmp/wire-$led.bin" python3 -B -m unittest discover -s "$here" -p test_receiver.py
done
cmp "$tmp/wire-0.bin" "$tmp/wire-1.bin"
echo 'PASS  Identical Mode D records with LEDs disabled and enabled'

for demo in 0 1; do
    for snake in 0 1; do
        build -DOBC_LEDS=1 -DOBC_LED_DEMO="$demo" -DOBC_LED_SERPENTINE="$snake" \
            -DOBC_LED_BRIGHTNESS="$((32 + 15*snake))" -DOBC_LED_EVENT_MS="$((160 + 105*snake))" \
            "$here/activity_test.cpp" "$src/activity.cpp" "$src/master_fsm.cpp" \
            "$src/scheduler.cpp" -o "$tmp/activity"
        "$tmp/activity"
    done
done
