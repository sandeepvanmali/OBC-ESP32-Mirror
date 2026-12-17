#!/bin/sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
arduino=$here/../Arduino
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
build() {
    "${CXX:-c++}" -std=c++17 -pthread -Wall -Wextra -Werror -I"$src" "$@"
}
test -f "$here/test_receiver.py"
# The sketches can be copied independently. Detect drift in their common firmware.
base="$arduino/ESP32_Master_Without_LED"
for profile in Onboard_LED RGB_LED; do
    other="$arduino/ESP32_Master_$profile"
    cmp "$base/esp32_io.h" "$other/esp32_io.h"
    for common in "$base"/src/*.cpp "$base"/src/*.h; do
        name=$(basename "$common")
        if [ "$name" != config.h ]; then
            cmp "$common" "$other/src/$name"
        fi
    done
done
echo 'PASS  Common firmware matches across all three sketches'

# Test each sketch's own source tree and configuration, with no profile overrides.
for profile in Without_LED Onboard_LED RGB_LED; do
    sketch=ESP32_Master_$profile
    src=$arduino/$sketch/src
    test -f "$arduino/$sketch/$sketch.ino"
    echo "Regression for $sketch"
    build "$here/regression.cpp" "$src"/*.cpp -o "$tmp/regression"
    "$tmp/regression" "$tmp/$profile.bin"
    OBC_D_WIRE="$tmp/$profile.bin" python3 -B -m unittest discover -s "$here" -p test_receiver.py
done
cmp "$tmp/Without_LED.bin" "$tmp/RGB_LED.bin"
cmp "$tmp/Without_LED.bin" "$tmp/Onboard_LED.bin"
echo 'PASS  Identical Mode D records across all three sketches'

for demo in 0 1; do
    src=$arduino/ESP32_Master_Onboard_LED/src
    build -DOBC_ONBOARD_ADDRESS="$demo" "$here/onboard_test.cpp" \
        "$src/onboard.cpp" "$src/master_fsm.cpp" "$src/scheduler.cpp" -o "$tmp/onboard"
    "$tmp/onboard"
    src=$arduino/ESP32_Master_RGB_LED/src
    for snake in 0 1; do
        build -DOBC_LED_DEMO="$demo" -DOBC_LED_SERPENTINE="$snake" \
            -DOBC_LED_BRIGHTNESS="$((32 + 15*snake))" -DOBC_LED_EVENT_MS="$((160 + 105*snake))" \
            "$here/activity_test.cpp" "$src/activity.cpp" "$src/master_fsm.cpp" \
            "$src/scheduler.cpp" -o "$tmp/activity"
        "$tmp/activity"
    done
done
