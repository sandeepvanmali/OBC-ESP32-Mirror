# OBC ESP32 mirror

A classic ESP32 runs the Arduino GIGA R1 master's compact protocol, channel scheduler and state machine. It collects data over SPI and streams records to a Python receiver over USB-UART at 115200 baud, 8N1. The initial SPI clock is 1 MHz, mode 0, 8-bit MSB first.

**Bench status.** Modes A and D passed on a physical ESP32 with internally generated FPGA data. Modes B and C compiled. Physical FPGA timing, data transfer and sustained ingress remain untested. **Keep FPGA MISO lines separate.** The audited Arty design drives JD8 without a deselect-controlled output enable.

[Measured results](docs/results.md) · [Source compatibility matrix](docs/compatibility.md) · [Wiring and hardware procedure](docs/wiring.md)

## Onboard LED demonstration

Use the **DOIT ESP32 DEVKIT V1** profile and its GPIO2 user LED. The [onboard guide](docs/onboard-led.md) shows the enable flags, pulse legend and Mode A Serial Monitor walkthrough. Send `7` with the address option enabled to identify a successful S1 CH3 transfer. Only the USB data cable is required. The indicator is off by default in source. The enabled Mode A build passed the five-cycle physical check and the S1 CH3 visual check.

## Optional 4 × 4 activity display

The [LED guide](docs/led-display.md) covers GPIO33 wiring, mapping, colours, the paced Mode A walkthrough and memory results. The display defaults to **off**. The original [physical results](docs/results.md) apply to baseline `b59f7dd`. The external matrix has desktop and compile checks only. Its driver is excluded from the onboard build.

## Choose a mode

| Mode | Source | Output | What to do |
|---|---|---|---|
| A · standalone simulation, default | GIGA initial levels and arrivals on 16 logical channels | Readable cycles and heap statistics | Open the serial monitor or run the five-cycle checker. |
| B · SPI diagnostic | One physical Arty, ID 0 | Readable request and comparison results | After Arty Ready, send `s`, `i` or one digit `0`–`3` as described in [Stage 6](docs/wiring.md#stage-6--one-fpga-in-mode-b). |
| C · production capture | Physical SPI, one board initially | Compact binary UART | Start the receiver only after the Arty reports Ready. Stop ingress before ending the session. |
| D · standalone UART test | Finite, internally generated FPGA data on all 16 channels | Production FIFO, UART worker and compact records | Run the receiver in D. It checks all bytes, files, metadata and device totals. |

A and D need only the ESP32 and a USB data cable. Use one program at a time on its serial port. Reset or reconnect before starting a new session. The board remains in the most recently uploaded mode until reflashed.

## Terminal setup on macOS

Run from the project root. The commands below use the Arduino IDE's bundled CLI, classic ESP32 Dev Module core 3.3.12, esptool 5.3.1 and Python 3. A recent C++17 compiler and C11 compiler are needed for desktop tests.

```sh
cd "$HOME/Documents/GitHub/OBC-ESP32-Mirror"
CLI="/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli"
ESP="$HOME/Library/Arduino15/packages/esp32/tools/esptool_py/5.3.1/esptool"
FQBN=esp32:esp32:esp32:UploadSpeed=115200
SKETCH=Arduino/ESP32_SPI_MASTER
"$CLI" core list
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install pyserial==3.5
python3 -m serial.tools.list_ports -v
"$CLI" board list
```

Select the actual CP2102 port from this list. The verified port on the test Mac was `/dev/cu.usbserial-0001`, VID:PID `10C4:EA60`. Close Serial Monitor before probing or uploading. The probe resets the board and reads its flash identity.

```sh
PORT=/dev/cu.usbserial-0001
"$ESP" --port "$PORT" --baud 115200 flash-id
```

Confirm the intended classic ESP32 before writing firmware. The test device reported ESP32-D0WD-V3 revision 3.1, dual core, 4 MB flash. Confirm GPIO labels on the physical carrier before wiring.

## Terminal tests and builds

The self-contained suite runs the production C++ and Python receiver tests with LEDs off and on, compares the binary records and tests the LED mappings, event trace and pulses. It uses temporary build directories.

```sh
sh OBC_PC_TEST/run.sh
```

The optional cross-check uses two read-only source trees at the [pinned revisions](docs/compatibility.md). If the slave is absent, clone it into a fresh temporary directory. Run these commands in the same shell.

```sh
GIGA="$HOME/Documents/GitHub/OBC-Master-Controller"
REFS="$(mktemp -d)"
git clone --branch master --single-branch https://github.com/VISHALN1509/major_slave.git "$REFS/major_slave"
git -C "$REFS/major_slave" checkout --detach 9c58441161685ca151bf2cdaca14465ab2193fea
git -C "$GIGA" rev-parse HEAD
sh OBC_PC_TEST/cross_protocol.sh "$GIGA" "$REFS/major_slave"
```

The next block compiles all modes without changing the board. Rebuild after changing configuration. `OBC_SLAVES` selects consecutive addresses starting at 0 in C. A and D always use four logical slaves, B always selects board 0.

```sh
for MODE in A B C D; do
  "$CLI" compile -b "$FQBN" --warnings all \
    --build-property "compiler.cpp.extra_flags=-DOBC_MODE=MODE_$MODE" \
    --build-path "$PWD/build/$MODE" "$SKETCH" || break
done
```

Each upload command below replaces firmware. Use only the intended mode and a successful build. Running the checker after an A upload pulses EN through RTS to capture the first five complete cycles, including the initial residuals.

```sh
"$CLI" upload -p "$PORT" -b "$FQBN" --input-dir "$PWD/build/A" "$SKETCH"
mkdir -p captures
python3 OBC_PC_TEST/monitor_a.py --port "$PORT" --out "captures/mode-a-$(date +%Y%m%d-%H%M%S).txt"
```

For the physical USB-UART test, upload D and run the finite receiver. The last lines should report 17 records and 148246 payload bytes with all 16 files and the full CSV verified.

```sh
"$CLI" upload -p "$PORT" -b "$FQBN" --input-dir "$PWD/build/D" "$SKETCH"
python3 OBC_HOST_PC/serial_receiver.py --port "$PORT" --mode D --reset
```

For B, first follow the [one-board wiring and preload procedure](docs/wiring.md). Hold traffic until Ready. Quit the monitor before any subsequent upload.

```sh
"$CLI" upload -p "$PORT" -b "$FQBN" --input-dir "$PWD/build/B" "$SKETCH"
"$CLI" monitor -p "$PORT" --config baudrate=115200
```

For C, first pass single-board diagnostics, qualify the timing guards and use an idle input source until capture starts. After the source stops, let residual data drain and press Ctrl-C once to request STOP. Allow the selected transfer pass and queue to complete. Check the final host and device totals.

```sh
"$CLI" upload -p "$PORT" -b "$FQBN" --input-dir "$PWD/build/C" "$SKETCH"
python3 OBC_HOST_PC/serial_receiver.py --port "$PORT" --mode C --slaves 1 --reset
```

**Four-board build only.** Use the following configuration only once each return path is isolated and tested. The assertion flag records an operator decision. It cannot change the electrical design. For deployment use the separate C4 directory and match the host with `--slaves 4`.

```sh
"$CLI" compile -b "$FQBN" --warnings all \
  --build-property "compiler.cpp.extra_flags=-DOBC_MODE=MODE_C -DOBC_SLAVES=4 -DOBC_MISO_ISOLATED=1" \
  --build-path "$PWD/build/C4" "$SKETCH"
```

## Arduino IDE alternative

1. Open `Arduino/ESP32_SPI_MASTER/ESP32_SPI_MASTER.ino` with its sibling header and entire `src` directory in place. Choose **ESP32 Dev Module**, core 3.3.12, correct port, **Upload Speed 115200** and **Core Debug Level None**.
2. **Source edit** — in `src/config.h` set the default `OBC_MODE` to `MODE_A`, `MODE_B`, `MODE_C` or `MODE_D`. The timing constants and physical slave count are in the same file. CLI flags override the defaults.
3. **IDE actions** — Verify, then Upload when ready to replace the current program. For A or B open Serial Monitor at 115200. For C or D close it and use the matching Python command from Terminal.

## Capture contract

The receiver creates a fresh timestamped directory under `captures/`. Use `--out PATH` to name a new session. Wire addresses and diagnostic labels start at zero. CSV and filenames start at one, matching GIGA host convention. A complete record goes to `S1_CH1.bin` through `S4_CH4.bin` for the configured boards. `transfer_log.csv` records elapsed host time, record index, address, header, ACK, flags, length and file offsets. `device_stats.txt` is the requested post-session report.

- Optionally use `--reset` on the verified CP2102 carrier. It holds EN low and drains stale adapter input before boot. Without this option press EN if needed. No flow control or line conversion is used.
- The ESP32 repeats `OBC READY D 4` or, for example, `OBC READY C 1`. The host discards boot text until the exact expected READY, sends `START D` or `START C` once and requires the matching `OBC BINARY D 4` or `OBC BINARY C 1`. Session lines end with LF. Another identical READY already queued is allowed before BINARY.
- Immediately after BINARY come only records of **packed ACK/address byte, length MSB, length LSB, N payload bytes**. N is 1–65535. ACK and flags must be zero. No CRC, padding, trailer or sequence field is added.
- D ends after its known workload. C accepts `STOP` from the host, then finishes any active pass and drains the UART. The receiver waits for a quiet record boundary. Only after capture ends does the host ask for `STATS` and the board reply `OBC DONE` with totals, memory, FIFO peak, waits, unused worker stack and fault. Reset for another session.
- In C, silence can mean empty inputs or a halted master. The receiver warns after 30 seconds and can request the fault report on stop. An unexpected reply, invalid record, truncated data, bad total or device fault fails capture. Preserve the incomplete directory for investigation and begin a new session. Never concatenate interrupted captures or blindly retry a physical READ. A USB disconnect may lose records even if the UART accepted them.

Fault codes are 0 healthy, 1 FIFO allocation, 2 SPI initialization, 3 worker creation, 4 STATUS, 5 FIFO wait, 6 READ, 7 UART and 8 data verification. Diagnostics stay outside the binary stream. A test pattern detects errors in known data. This compact protocol cannot guarantee exactly-once delivery or detect every arbitrary payload change.

## Short demonstration for the project guide

1. Show the [compatibility matrix](docs/compatibility.md) and the desktop test output. Point out that a single master scans all active channels before draining selected lengths.
2. Run A, or open the captured five-cycle log. Follow S0 CH1 from 64 bytes through equal counts 1, 2 and 3. On cycle 3 it flushes all 64 bytes. Compare this with S2 CH3's 2048-byte first READ.
3. Run D with the ESP32 alone. Show the 16 files and the two rows for `S3_CH2.bin` at offsets 0 and 65535. Explain how the 65536-byte channel drains as 65535 then 1.
4. End with the distinction between validated USB transport and pending physical FPGA SPI. Show JD7–JD10 and explain why the other MISO wires must remain disconnected.
