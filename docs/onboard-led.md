# Onboard activity LED · DOIT ESP32 DEVKIT V1

Use the board's programmable **GPIO2** LED and the USB data cable. The power light may stay on continuously. The sketch uses the separate user LED. No other hardware or software display is needed.

## Show it in Arduino Serial Monitor

Use the Mode A build with both onboard flags enabled. If that image is already installed, leave it in place. An ordinary Arduino IDE Upload with the repository defaults turns the indicator off.

1. Choose **Tools → Board → esp32 → DOIT ESP32 DEVKIT V1** and **Tools → Port → /dev/cu.usbserial-0001** on the test Mac. Open **Tools → Serial Monitor** at **115200 baud**, with **No line ending**. Close other serial clients.
2. Press **EN** once. Show the solid startup light, then the first short STATUS pulse. Point to the 16 occupancy lines. They describe the snapshot taken before the READs.
3. In cycle 1, show `S2 CH1 occupancy=128 equal=0 READ=128 NORMAL`. A longer flash means at least one normal selection. Three fast flashes signal successful transfers. Check `Successful=7 failed=0 bytes=4906 pattern=PASS`.
4. Follow `S0 CH1` at 64 bytes. Its equal count goes from 1 to 2 to 3. In cycle 3, show `READ=64 RESIDUAL` and the extra double flash. The first three cycles can be repeated with EN.
5. Send the single character **7**. On the next successful S1 CH3 transfer, look for `LED cycle=… S1 CH3 long=2 short=4`. Count **two long flashes**, a gap, then **four short flashes**. Collection continues during the code. Ordinary indications resume automatically.

### Signal key

| User LED | Meaning | Serial evidence |
|---|---|---|
| Solid during setup | Initialization | `OBC A ESP32`, then the FIFO line |
| One short flash, 50 ms | STATUS polling started | Occupancy lines report the resulting values |
| One long flash, 150 ms | Normal flush selected | `READ=… NORMAL` at 128 bytes or more |
| Two 90 ms flashes | Residual flush selected | `equal=3 READ=… RESIDUAL` for 1–127 bytes |
| Three fast 40 ms flashes | One or more transfers completed successfully | `received=… SUCCESS` and the cycle summary |
| Repeating 125 ms on, 125 ms off | Latched communication, transfer, verification or setup fault | Inspect the reported error, correct it and reset |
| Off between patterns | Idle, no pending indication | No additional status line needed |

The LED summarizes a burst. Seven successes in a pass produce one group of three flashes. A pass containing both kinds of selection can show both signals. Use the cycle summary for exact counts. A local READ completion cannot prove FPGA commitment or host delivery. Mode A uses internal simulated inputs.

### Address commands

Send **one hexadecimal digit** for `4 × slave ID + channel ID`. The code represents an actual successful transfer for the requested address. A new digit replaces the pending request. Send **-** to cancel a pending request. An address that stays empty will stay silent.

| Slave | CH0 | CH1 | CH2 | CH3 |
|---|---:|---:|---:|---:|
| S0 | 0 | 1 | 2 | 3 |
| S1 | 4 | 5 | 6 | **7** |
| S2 | 8 | 9 | A | B |
| S3 | C | D | E | F |

The first group uses **slave ID + 1** long pulses of 280 ms. The second uses **channel ID + 1** short pulses of 90 ms. Subtract one from each count to recover the zero-based IDs. The gap between groups is 560 ms. The marker names the triggering cycle. Later cycle lines can scroll past while you count. During an address code, regular LED patterns are suppressed and failures take priority.

## Pin and build settings

The carrier marking identifies a DOIT ESP32 DEVKIT V1. In Arduino-ESP32 3.3.12 [boards.txt](https://github.com/espressif/arduino-esp32/blob/3.3.12/boards.txt) selects `doitESP32devkitV1`. Its [pin definition](https://github.com/espressif/arduino-esp32/blob/3.3.12/variants/doitESP32devkitV1/pins_arduino.h#L6) defines `LED_BUILTIN` as **2**. This is independent of SCK/MISO/MOSI 18/19/23, CS 25/26/27/32 and UART0 1/3. The generic ESP32 Dev Module has no LED assignment. The CP2102 identifier alone does not identify the carrier.

The flags in `Arduino/ESP32_SPI_MASTER/src/config.h` default to off. Use `OBC_ONBOARD_LED=1` for activity, and optionally `OBC_ONBOARD_ADDRESS=1` for Mode A commands. Leave `OBC_LEDS=0`. GPIO2 is driven active-high by default. Set `OBC_ONBOARD_ACTIVE_LOW=1` only for an inverted carrier. For the earlier generic board profile on this confirmed DOIT board, also pass `-DOBC_ONBOARD_PIN=2`.

Compile the demonstration on the Mac without writing flash.

```sh
cd "$HOME/Documents/GitHub/OBC-ESP32-Mirror"
CLI="/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli"
BOARD=esp32:esp32:esp32doit-devkit-v1:UploadSpeed=115200
BUILD="$(mktemp -d)/onboard-a"
"$CLI" compile -b "$BOARD" --warnings all --build-path "$BUILD" \
  --build-property "compiler.cpp.extra_flags=-DOBC_MODE=MODE_A -DOBC_ONBOARD_LED=1 -DOBC_ONBOARD_ADDRESS=1" \
  Arduino/ESP32_SPI_MASTER
```

For an approved installation only, confirm the device and close Serial Monitor before using the successful build from that same Terminal.

```sh
"$CLI" upload -b "$BOARD" -p /dev/cu.usbserial-0001 --input-dir "$BUILD" Arduino/ESP32_SPI_MASTER
```

## What drives the light

The actual master FSM and scheduler publish STATUS, selection, success and failure events through `src/activity.h`. Mode B reports direct diagnostic operations and makes no scheduler selections. `src/onboard.cpp` coalesces repeated events using single-writer atomic counters. `onboard_gpio.h` runs a 10 ms ESP timer callback and only changes the pin on level transitions. There are no added sleeps, delays or waits in the scheduler, SPI or UART paths. The first dark gap separates startup from polling.

Only Mode A with the address option accepts the extra commands and prints the LED marker. The text is sent after cycle verification. C and D retain the compact binary format. The timer callback never logs. If the timer cannot be started, the sketch reports `Onboard LED unavailable` during startup and continues the master workload. If the user LED remains dark, check the startup message, board profile and enable flags before considering polarity.

Run `sh OBC_PC_TEST/run.sh` to check the real scheduler, FIFO, SPI, receiver and software pulse timing. The cross-implementation suite uses the GIGA and slave source checkouts described in the repository README. The original physical evidence and source at `b59f7dd` remain separate from the new firmware.

## Validation · 17 December 2026

**Physical Mode A on the identified DOIT board passed.** The upload helper checked the USB adapter, matched the original chip identity and verified the four flash writes. The first monitor capture lacked the cycle 2 label. It was retained and excluded. A fresh five-cycle capture after reset passed without another firmware write. All 136 serial lines matched the original Mode A reference apart from heap readings.

| Cycle | Successful | Failed | Payload bytes | Cumulative bytes |
|---|---:|---:|---:|---:|
| 1 | 7 | 0 | 4,906 | 4,906 |
| 2 | 7 | 0 | 1,560 | 6,466 |
| 3 | 12 | 0 | 1,925 | 8,391 |
| 4 | 6 | 0 | 1,408 | 9,799 |
| 5 | 7 | 0 | 1,536 | 11,335 |

The physical run reported 252,236 bytes of free heap, minimum heap 225,468 and peak FIFO occupancy 4,927 of 73,728 bytes. The separate command check in cycle 6 logged `S1 CH3 received=128 SUCCESS` and `LED cycle=6 S1 CH3 long=2 short=4`. The board owner visually confirmed **two long and four short flashes**. Other address codes and timing values were tested in software. No electrical timing or physical FPGA test was performed.

The tested application image has SHA-256 `05ac1e06079efb27f4d2b876defd31040912eddaf5fe50174779b05896735b99`. With address commands it uses 280,388 bytes of flash and 23,244 bytes of static RAM, 1,852 and 88 bytes above the DOIT Mode A build with the indicator off.

| DOIT profile | LED off flash / static RAM, bytes | Activity only flash / static RAM, bytes |
|---|---:|---:|
| A | 278,536 / 23,156 | 279,752 / 23,212 |
| B | 280,600 / 22,964 | 281,624 / 23,012 |
| C | 282,804 / 22,876 | 283,948 / 22,948 |
| D | 280,112 / 23,068 | 281,436 / 23,140 |

Eleven builds passed, covering the eight above, the DOIT address demonstration, the generic profile with explicit GPIO2 and address commands, and a compile-only four-slave C configuration. Multi-board MISO isolation is still required.

Desktop checks passed for all 16 address patterns, rollover, idle and fault handling. A separate sketch harness reproduced the original Mode D capture's 148,297 wire bytes with the onboard LED off, on and during simulated timer failures. The physical D evidence belongs to the original firmware. Only the new Mode A image was installed.
