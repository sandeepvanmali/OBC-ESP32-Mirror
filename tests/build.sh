#!/bin/sh
# Isolate each sketch from its siblings. Compile only, never open a serial port.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
cli=${ARDUINO_CLI:-arduino-cli}
if ! command -v "$cli" >/dev/null 2>&1 && [ -z "${ARDUINO_CLI:-}" ]; then
    cli="/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli"
fi
board=${FQBN:-esp32:esp32:esp32doit-devkit-v1:UploadSpeed=115200}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for version in Without_LED Onboard_LED RGB_LED; do
    name=ESP32_Master_$version
    sketch="$tmp/$version/$name"
    mkdir -p "$tmp/$version"
    cp -R "$root/Arduino/$name" "$sketch"
    test -f "$sketch/$name.ino"
    for mode in A B C D; do
        echo "Compiling $name · $mode"
        # A uses exactly the out-of-box configuration, with no external defines.
        if [ "$mode" = A ]; then
            set --
        else
            set -- --build-property "compiler.cpp.extra_flags=-DOBC_MODE=MODE_$mode"
        fi
        "$cli" compile --warnings all -b "$board" -j "${JOBS:-6}" \
            --build-path "$tmp/build-$version-$mode" "$@" "$sketch"
    done
done
