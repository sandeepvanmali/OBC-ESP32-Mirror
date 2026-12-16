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
for led in off matrix onboard; do
    case "$led" in
        off) flag=-DOBC_LEDS=0 ;;
        matrix) flag=-DOBC_LEDS=1 ;;
        onboard) flag=-DOBC_ONBOARD_LED=1 ;;
    esac
    echo "Regression with $flag"
    build "$flag" "$here/regression.cpp" "$src"/*.cpp -o "$tmp/regression"
    "$tmp/regression" "$tmp/wire-$led.bin"
    OBC_D_WIRE="$tmp/wire-$led.bin" python3 -B -m unittest discover -s "$here" -p test_receiver.py
done
cmp "$tmp/wire-off.bin" "$tmp/wire-matrix.bin"
cmp "$tmp/wire-off.bin" "$tmp/wire-onboard.bin"
echo 'PASS  Identical Mode D records with LEDs disabled and enabled'

for demo in 0 1; do
    build -DOBC_ONBOARD_LED=1 -DOBC_ONBOARD_ADDRESS="$demo" "$here/onboard_test.cpp" \
        "$src/onboard.cpp" "$src/master_fsm.cpp" "$src/scheduler.cpp" -o "$tmp/onboard"
    "$tmp/onboard"
    for snake in 0 1; do
        build -DOBC_LEDS=1 -DOBC_LED_DEMO="$demo" -DOBC_LED_SERPENTINE="$snake" \
            -DOBC_LED_BRIGHTNESS="$((32 + 15*snake))" -DOBC_LED_EVENT_MS="$((160 + 105*snake))" \
            "$here/activity_test.cpp" "$src/activity.cpp" "$src/master_fsm.cpp" \
            "$src/scheduler.cpp" -o "$tmp/activity"
        "$tmp/activity"
    done
done
