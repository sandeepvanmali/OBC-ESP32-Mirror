#!/bin/sh
# Use external read-only source trees. Keep objects and executables out of all repositories.
set -eu
if [ "$#" -ne 2 ]; then
    echo "Usage: $0 GIGA_ROOT SLAVE_ROOT" >&2
    exit 2
fi
here=$(cd "$(dirname "$0")" && pwd)
giga=$1/Arduino/GIGA_SPI_MASTER_TEST
app=$2/slave_coding/SLAVE_Application
src=$app/src
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cc11() { "${CC:-cc}" -std=c11 -Wall -Wextra -Werror "$@"; }
cc11 -c "$src/channel_buffer.c" -o "$tmp/ring.o"
cc11 -c "$src/spi_protocol.c" -o "$tmp/slave.o"
# Both masters export the same symbols. Link them separately with the same slave.
for profile in giga 0 1 onboard; do
    if [ "$profile" = giga ]; then
        master=$giga
        flag=
    else
        master=$here/../Arduino/ESP32_SPI_MASTER/src
        if [ "$profile" = onboard ]; then
            flag=-DOBC_ONBOARD_LED=1
        else
            flag=-DOBC_LEDS=$profile
        fi
    fi
    echo "Checking $master $flag against $src"
    "${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror ${flag:+"$flag"} -I"$master" -I"$src" \
        -isystem "$1/OBC_PC_TEST" "$master/protocol.cpp" "$here/cross_protocol.cpp" \
        "$tmp/ring.o" "$tmp/slave.o" -o "$tmp/exchange"
    "$tmp/exchange"
done

# Equivalent to the slave's tests/run.ps1 using the BSP headers tracked in Git.
bsp=$2/slave_coding/SLAVE_PLATFORM/microblaze_0/standalone_microblaze_0/bsp/include
tests=$app/tests
cc11 "$tmp/ring.o" "$tmp/slave.o" "$tests/test_controller.c" -o "$tmp/controller"
"$tmp/controller"
cc11 -I"$tests/mock" "$tmp/ring.o" "$tmp/slave.o" "$src/spi4_fsm.c" \
    "$tests/test_spi4.c" -o "$tmp/spi4"
"$tmp/spi4"
cc11 -I"$tests/mock" -idirafter "$bsp" -Dmain=slave_firmware_main \
    -c "$src/main.c" -o "$tmp/main.o"
cc11 -I"$tests/mock" -I"$src" -idirafter "$bsp" "$tmp/ring.o" "$tmp/main.o" \
    "$src/platform_hw.c" "$tests/test_obc.c" -o "$tmp/obc"
"$tmp/obc"
for mask in 0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15; do "$tmp/obc" "$mask"; done
echo 'PASS  Slave foreground loop for all 16 transport masks'

# Reproduce the GIGA baseline used by the Mode A regression.
"${CXX:-c++}" -std=c++17 -I"$giga" -I"$1/OBC_PC_TEST" \
    "$1/OBC_PC_TEST/pc_main.cpp" "$giga/protocol.cpp" "$giga/master_buffer.cpp" \
    "$giga/scheduler.cpp" "$giga/master_fsm.cpp" "$giga/simulation.cpp" -o "$tmp/giga"
"$tmp/giga" > "$tmp/giga.log"
tail -11 "$tmp/giga.log"
grep -qx 'ALL PAYLOAD CHECKS PASSED' "$tmp/giga.log"
grep -qx 'Records verified: 716' "$tmp/giga.log"
grep -qx 'Host verified bytes: 158791' "$tmp/giga.log"
