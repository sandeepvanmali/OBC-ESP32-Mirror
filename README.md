# OBC ESP32 Mirror

A classic ESP32 implementation of the Arduino GIGA R1 master for a 16-channel on-board computer (OBC) data collector. It preserves the GIGA polling order, flush rules and compact SPI messages while sending captured records to a computer over **115200 baud USB–UART**. It provides a way to demonstrate arbitration, verify byte accounting and qualify one FPGA link at a time.

**Validation status** — All three sketches compile in Modes A–D and pass desktop regression tests. Earlier physical ESP32 runs verified the Mode A scheduler, a GPIO2 address indication and Mode D USB delivery with internally generated inputs. **Physical FPGA communication and the WS2812B matrix remain unverified.** See the [measurements and test logs](docs/results.md).

> **Before wiring FPGA boards**
>
> Start with a single board at ID 0. The inspected FPGA design can drive MISO while deselected. Keep other return lines disconnected until isolation is implemented and verified. Read the [wiring and qualification procedure](docs/wiring.md).

## Choose a sketch

Each folder is a complete Arduino sketch with its own matching `.ino`, configuration, sources and instructions. Copy the whole folder if using it separately. All three start in **Mode A**.

| Sketch and guide | Default behaviour | Best first demonstration |
|---|---|---|
| [ESP32_Master_Without_LED](Arduino/ESP32_Master_Without_LED/README.md) | Both indicators disabled | Watch all 16 occupancy lines and byte totals over USB. |
| [ESP32_Master_Onboard_LED](Arduino/ESP32_Master_Onboard_LED/README.md) | Active-high GPIO2, Mode A address commands enabled | Send `7` to identify slave 1, channel 3. No external display is needed. |
| [ESP32_Master_RGB_LED](Arduino/ESP32_Master_RGB_LED/README.md) | GPIO33, 16 WS2812B pixels, live snapshots | Use the 4 × 4 view to follow selection and transfer results. |

## Build and demonstrate in Arduino IDE

1. Install the Espressif **esp32** board package in Boards Manager. The tested version is **3.3.12**. Select **Tools → Board → esp32 → DOIT ESP32 DEVKIT V1** for the tested classic ESP32 carrier. Set **Core Debug Level → None** where available and **Upload Speed → 115200**. The application baud rate is set separately in the source.
2. Open the `.ino` matching the chosen folder. To change operating mode, edit the default `#define OBC_MODE MODE_A` in that sketch's `src/config.h`. Use one of the four symbols below. Leave their numeric definitions intact. Set `OBC_LED_DEMO` back to `0` before leaving RGB Mode A.
3. Click **Verify** to compile. This leaves flash unchanged. **Upload replaces the installed firmware.** If the desired image is already installed, skip uploading. Otherwise confirm wiring and power, connect by USB data cable, select the board's port, close serial clients and click **Upload**.
4. For A or B open **Tools → Serial Monitor** at **115200 baud**, **No line ending**. Press **EN** once to repeat startup. For C or D keep Serial Monitor closed and use the Python receiver below.

| `OBC_MODE` | Source | How to use it |
|---|---|---|
| `MODE_A` | Four logical slaves with generated arrivals | Runs the real scheduling and FIFO code. Prints each snapshot, selection, READ result and pattern check with one-second display pacing. |
| `MODE_B` | One physical FPGA, ID 0 | Manual diagnostics bypass arbitration. Send `s` for four STATUS requests, `i` for the wrong-ID probe, or `0`–`3` to read a nonempty channel and check its known pattern and remaining occupancy. Reads consume data. Pause ingress first. |
| `MODE_C` | Physical SPI, one slave by default | Continuous scheduled collection with binary UART delivery. Set `OBC_SLAVES` to the qualified count. Multiple boards require verified MISO isolation before setting `OBC_MISO_ISOLATED=1`. |
| `MODE_D` | Four logical slaves with a finite workload | Four scheduling cycles exercise all 16 channels, backpressure and the 65,536-byte case. The receiver checks record order, contents, saved files and CSV. |

### A one-minute Mode A walkthrough

1. **Show the snapshot.** Each cycle polls slave 0 channels 0–3, then repeats for slaves 1–3. The master completes the snapshot before choosing reads.
2. **Explain normal flushing.** Find `S2 CH1 occupancy=128 equal=0 READ=128 NORMAL` in cycle 1. Exactly 128 qualifies. The cycle selects seven reads for 4,906 bytes. Compare `requested` with the successful byte count.
3. **Follow a residual.** S0 CH1 stays at 64 bytes for three observations. The `equal` count goes 1 → 2 → 3. In cycle 3 the master selects `READ=64 RESIDUAL`. A changing count would restart the observation history.
4. **Check delivery.** Read `pattern=PASS` and the cumulative total. The [reference trace](docs/validation/baseline-a.txt) shows 39 successful reads, zero failures and 11,335 payload bytes through cycle 5. These are local pattern checks with generated inputs.
5. **With the onboard sketch**, send `7` once and wait for the next successful S1 CH3 read. The monitor prints the triggering cycle. Count two long flashes and four short flashes. The master continues running during the indication.

## System architecture

The [GIGA R1 master](https://github.com/sandeepvanmali/OBC-Master-Controller/tree/181d4f8f5487e9376cda4b45fe34369b121f8060/Arduino/GIGA_SPI_MASTER_TEST) is the behavioural reference. It collects channel data and batches host records for Ethernet. The ESP32 uses a smaller ring and a UART worker to exercise the same scheduling and compact records on a USB-connected board. The [Arty slave application](https://github.com/VISHALN1509/major_slave/tree/9c58441161685ca151bf2cdaca14465ab2193fea/slave_coding/SLAVE_Application) owns the input buffers. Neither external repository is required to compile a sketch.

```text
Generation in A / D ──────────────────┐
                                      ▼
4 FPGA slaves × 4 channels ── SPI ── ESP32 master ── 72 KiB FIFO ──┬─ A / B   local checks + text
  IDs 0–3, channels 0–3      B / C     │                          └─ C / D   UART0 → USB → Python
  64 KiB per channel                    └─ optional GPIO2 or RGB indications            │
                                                                              channel files + CSV
```

The master owns the bus. Arbitration determines which channels to drain in a pass. It selects one slave at a time with active-low chip select (CS). The channel sub-address selects one of that slave's four rings. The [compatibility matrix](docs/compatibility.md) compares source files, response rules, memory use and hardware assumptions at the pinned revisions.

### Compact SPI protocol

SPI uses mode 0, MSB first, 8-bit transfers. Every operation has **two CS assertions**. Send the request, release CS, allow response preparation, then assert the same CS and clock the reply with zero MOSI bytes. Hold CS low across the whole reply, including any payload and ring wrap. The [codec](Arduino/ESP32_Master_Without_LED/src/protocol.cpp) and [transaction code](Arduino/ESP32_Master_Without_LED/src/spi_transaction.cpp) are identical in each sketch.

| First byte | Bits 7–6 | Bits 5–4 | Bits 3–2 | Bits 1–0 |
|---|---|---|---|---|
| Request | Slave address | Channel sub-address | Command | Flags `00` |
| Reply | Locked slave ID | Requested channel | ACK | Flags `00` |

The first byte is `(slave << 6) | (channel << 4) | (code << 2)` with flags cleared. Commands are `00` STATUS, `01` READ, `10` WRITE and `11` CONTROL. The current slave supports STATUS and READ. ACK values are `00` OK, `01` ERROR, `10` BUSY and `11` INVALID. BUSY is defined but unused by the inspected slave. The master checks the full reply header and the returned READ length.

All lengths are unsigned 16-bit **big-endian**. The following hexadecimal example uses slave 1 (`01`), channel 3 (`11`) and 128 bytes (`00 80`).

| Operation | Master request | Slave reply | Bytes clocked |
|---|---|---|---:|
| STATUS | `70` | `70 00 80` | 1 + 3 |
| READ | `74 00 80` | `70 00 80` followed by exactly 128 data bytes | 3 + 3 + 128 |
| Wrong-ID probe on physical CS0 | `60` asks for S1 CH2 | `2C 00 00` reports S0 CH2 and INVALID | 1 + 3 |

STATUS reports occupancy without reserving bytes. A valid READ requests 1–65,535 available bytes. A 65,536-byte full ring reports `FF FF`. With no new arrivals, reading 65,535 leaves one byte for a later residual flush. The successful READ reply becomes the host record unchanged. There is **no CRC, sequence field, padding or automatic replay**. A valid header cannot establish remote commitment or detect arbitrary payload corruption.

### Master FSM and arbitration

```text
IDLE → POLL_STATUS → EVALUATE → TRANSFER → CYCLE_COMPLETE → IDLE
            │                       │
            └──── poll fault ───────┴──── read fault ───→ ERROR (latched)
```

The [state machine](Arduino/ESP32_Master_Without_LED/src/master_fsm.cpp) advances one transition per call. The [scheduler](Arduino/ESP32_Master_Without_LED/src/scheduler.cpp) takes a complete snapshot in ascending slave and channel order. Physical STATUS allows up to three attempts. An invalid poll prevents a partial snapshot from initiating transfers.

| Valid occupancy | Decision |
|---|---|
| 0 | Clear the residual counter and leave the channel idle. |
| 1–127 | The first observation counts as one. A change restarts at one. Select the full residual on the third equal observation. |
| ≥128 | Select the entire reported occupancy in this pass, including exactly 128. |

The transfer pass drains all selections in the same order before repolling. A completed read clears channel history. A failed or ambiguous READ stops the pass because the slave may already have consumed the bytes. Check the source counters and restart from a known state.

### FIFO and byte accounting

The [master ring](Arduino/ESP32_Master_Without_LED/src/master_buffer.cpp) allocates **73,728 bytes** once at startup. Reserve `N + 3` bytes before a READ. The largest record consumes 65,538 bytes and leaves 8,190. The producer fills up to two spans at the wrap boundary and publishes only a complete record. A failed read cancels the reservation.

A and B verify records locally. C and D run a priority-1 FreeRTOS UART worker on core 0 with a 4,096-byte stack. A partial write advances a private offset. The whole record remains charged to FIFO occupancy until the driver accepts its last byte. The 128-byte UART write limit is independent of the scheduler threshold. Driver acceptance alone cannot establish that a computer saved the bytes.

- For `k` records with `P` payload bytes, binary UART traffic is `P + 3k` bytes. Channel files hold only the `P` payload bytes.
- For a settled, loss-free workload, generated bytes equal received payload plus unread source bytes plus any payload still in transit. Account separately for source drops and partial records. FIFO occupancy includes headers.
- In the 100-cycle desktop comparison, `160,519 generated = 158,791 verified + 1,728 remaining`. The master ring ended empty.

## Wiring and indicators

The pin table follows the [ESP32 bus implementation](Arduino/ESP32_Master_Without_LED/esp32_io.h) and the DOIT ESP32 DEVKIT V1 profile. A and D use internal data and need no FPGA wiring. Disconnect power before wiring. Use 3.3 V logic, separate board supplies and common ground. Confirm the actual header labels and board revision.

```text
Single Arty A7-100T, ID 0                         Optional RGB panel
ESP32 GPIO23 MOSI ─────────────→ JD7  (E2)        GPIO33 → SN74AHCT125 → 330 Ω → DIN
ESP32 GPIO19 MISO ←───────────── JD8  (D2)        external 5 V ──┬──→ buffer VCC
ESP32 GPIO18 SCK  ─────────────→ JD9  (H2)                       └──→ matrix +5 V
ESP32 GPIO25 CS0  ─────────────→ JD10 (G2)        ESP32 GND ── buffer GND ── matrix GND
ESP32 GND         ────────────── JD11 or JD5                      └── supply negative
```

| Function | ESP32 GPIO | Notes |
|---|---|---|
| CS0, CS1, CS2, CS3 | 25, 26, 27, 32 | One active-low output per slave ID. Hold high during reset. Start with CS0 only. |
| SCK, MOSI, MISO | 18, 23, 19 | Bring-up at 1 MHz. Leave JD6 and JD12 power pins disconnected. |
| USB–UART | TX 1, RX 3 | UART0 through the USB bridge, 115200 8N1. |
| Onboard LED | 2 | Active high on the tested DOIT board. The power light is separate. |
| RGB data | 33 | Use a 3.3 V to 5 V buffer and an external regulated supply. |

**MISO qualification.** The inspected SPI4 design routes `io1_o` directly to the output and leaves `io1_t` unused. Do not tie multiple JD8 outputs together. Qualify a single board in B first. For more boards use a verified multiplexer or a qualified tri-state design and prove isolation during reset, deselection and switching. The software flag only acknowledges this condition. See [pin assignments, pattern injection and timing tests](docs/wiring.md).

**Onboard LED.** A solid light means initialization. One 50 ms flash marks polling, one 150 ms flash marks a normal selection and two 90 ms flashes mark residual selection. Three 40 ms flashes summarize successful transfers. Repeating 125 ms on/off signals a latched fault. Idle is dark. Repeated events may merge. Mode A accepts a hexadecimal digit `0`–`F` for `4 × slave + channel`, or `-` to cancel. A successful match gives `slave + 1` long pulses then `channel + 1` short pulses. See the [address table](docs/onboard-led.md).

**RGB matrix.** The rows are slave IDs, the columns are channel IDs and the index is `4 × slave + channel`. Set `OBC_LED_SERPENTINE=1` to reverse physical rows 1 and 3. Follow the [complete power and buffer wiring](docs/led-display.md), including decoupling. Keep the external 5 V rail separate from ESP32 power.

| Off | Blue | Yellow | Green | Cyan | Purple | Blinking green | Red |
|---|---|---|---|---|---|---|---|
| Empty / idle | STATUS | Residual waiting | Normal selection | READ | Residual selection | Success | Fault |

RGB defaults are brightness 32, target refresh 50 Hz and 160 ms per event. A separate RMT task samples actual state and may miss short phases. For a slower Mode A demonstration set `OBC_LED_DEMO=1`. A bounded queue preserves event order for accepted cycles and can skip later cycles under load. The display can trail the console. Neither indicator adds delays to SPI or arbitration or inserts messages into the binary stream.

## Python host receiver

Use one serial client at a time. The following macOS commands assume this checkout and the CP2102 port seen on the bench. Substitute the port reported by the listing on your computer. Python 3.13 and pySerial 3.5 were used for validation.

```sh
cd "$HOME/Documents/GitHub/OBC-ESP32-Mirror"
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install -r host/requirements.txt
python3 -m serial.tools.list_ports -v
```

In a new Terminal session return to the repository and activate the environment again. Close Serial Monitor first. Choose the command that matches the **installed** firmware. The commands reset the board and do not reprogram it.

**Mode D** runs the finite USB transfer check.

```sh
python3 host/serial_receiver.py --port /dev/cu.usbserial-0001 --mode D --reset
```

Expect `Mode D verified all 16 channel files and the complete CSV log.` The [receiver](host/serial_receiver.py) creates a fresh `captures/YYYYMMDD_HHMMSS/` directory or accepts `--out` with a new directory name. It writes `S1_CH1.bin` through `S4_CH4.bin`, `transfer_log.csv` and `device_stats.txt`. Wire and console IDs start at zero. File and CSV IDs start at one, so S1 CH3 on the wire goes to `S2_CH4.bin`. The [reference capture](docs/validation/baseline-d.md) lists expected sizes.

**Mode C** uses the physical SPI link. Run only after one-board qualification. Match `--slaves` to the firmware. Stop ingress, allow residuals to drain, press **Ctrl-C once** and wait for the final report. Check the source pattern and counters independently. Mode C cannot validate arbitrary payload contents.

```sh
python3 host/serial_receiver.py --port /dev/cu.usbserial-0001 --mode C --slaves 1 --reset
```

**Mode A** has an optional five-cycle checker. It resets the board and requires a new output file. Use it in place of Serial Monitor.

```sh
mkdir -p captures
python3 tests/monitor_a.py --port /dev/cu.usbserial-0001 --out "captures/mode-a-$(date +%Y%m%d_%H%M%S).txt"
```

### UART session boundaries

At 115200 baud, 8 data bits, no parity and one stop bit, software and hardware flow control are disabled. The receiver handles line-oriented control outside the binary records.

```text
ESP32 → PC    OBC READY D 4
PC → ESP32    START D
ESP32 → PC    OBC BINARY D 4
ESP32 → PC    [packed ACK byte][length high][length low][N data bytes] ...
PC → ESP32    STATS
ESP32 → PC    OBC DONE D records=17 payload=148246 ... fault=0
```

Mode C substitutes `C` and the active slave count. The receiver sends `STOP` before requesting final statistics. No marker separates binary records. Treat unexpected text, a short record, a counter mismatch or a nonzero fault as an incomplete capture. Preserve the files and use a fresh directory for the next attempt.

## Timing and capacity calculations

These figures are **design calculations**. The [original GIGA configuration](https://github.com/sandeepvanmali/OBC-Master-Controller/blob/181d4f8f5487e9376cda4b45fe34369b121f8060/Arduino/GIGA_SPI_MASTER_TEST/config.h) targets 20 MHz SPI. The [ESP32 configuration](Arduino/ESP32_Master_Without_LED/src/config.h) starts at 1 MHz for qualification.

| Quantity | Calculation | Interpretation |
|---|---|---|
| GIGA ideal SPI rate | 20,000,000 / 8 | 2,500,000 bytes/s |
| Assumed 90% efficiency | 2,500,000 × 0.90 | 2,250,000 bytes/s effective design budget |
| Original input target | 128,000 × 4 × 4 | 512,000 bytes/s per FPGA, 2,048,000 total |
| STATUS sweep | 16 × (1 + 3) | 64 SPI overhead bytes |
| READ headers | `k × (3 + 3)` | 96 bytes if all 16 channels are read |
| Full pass | `P + 64 + 6k` | **160 overhead bytes** plus payload when `k = 16`, without retries |
| UART ceiling | 115,200 / 10 bits per byte | 11,520 wire bytes/s before record headers and pauses |

At 20 MHz the 160 overhead bytes take 64 µs of clock time, or about 71.1 µs at the assumed effective rate. The 90% assumption does not establish sustainable throughput. A pass with 32 request/response pairs and 50 µs turnaround alone spends 1.6 ms between phases. Use measured timing to replace the efficiency assumption when qualifying hardware.

For an ESP32 pass with 16 reads of 128 bytes, `P = 2,048`. At 1 MHz the 2,208 SPI bytes take 17.664 ms. The 64 CS assertions add 50 µs setup and 50 µs high each, or 6.400 ms. The request gap uses the larger of high time and preparation time. This gives **24.064 ms** before software overhead and stalls. Sending the 2,096 UART bytes takes at least **181.94 ms**. SPI and UART can overlap, but the serial path limits sustained input. Run C at reduced rates with margin for `payload bytes/s + 3 × records/s < 11,520`.

A full 73,728-byte FIFO needs 6.4 s at ideal UART speed. The space and no-progress timeouts are `2 × 6,400 + 1,000 = 13,800 ms`. Buffering absorbs bursts only. Measure drops at the source as well as the master and host.

## Validation and reproduction

| Evidence | Scope and result |
|---|---|
| [Current compiler output](docs/validation/build.txt) | 12/12 isolated builds passed. Mode A flash / static RAM in bytes were 278,536 / 23,156 without LED, 280,388 / 23,244 onboard and 296,557 / 25,652 RGB. |
| [Desktop regression](docs/validation/regression.txt) | All three profiles passed. Each verified 716 records in 100 cycles, a 20,000-record concurrent FIFO test and nine Python tests. Mode D bytes matched across the profiles. |
| [Native compatibility tests](docs/validation/cross.txt) | Each ESP32 codec and GIGA passed 16 addresses × 11 occupancies and 80 invalid requests against the slave C code. |
| [Earlier physical Mode A](docs/validation/baseline-a.txt) | Baseline `b59f7dd` on ESP32, 39 successes, 0 failures, 11,335 payload bytes over five cycles. |
| [Earlier physical Mode D](docs/validation/baseline-d.md) | Baseline USB–UART, 17 records, 148,246 payload bytes, 148,297 binary wire bytes, 16 files verified. Peak FIFO 71,337 bytes and fault code 0. |
| [Earlier onboard check](docs/validation/onboard-address.txt) | GPIO2 work recorded in `d139e30` reproduced the five cycles. The owner observed the two long and four short flashes for `7`. |
| [RGB work](docs/led-display.md) | `b107e2c` introduced the RMT implementation. Both layouts and rendering modes have software coverage. Physical panel behaviour remains open. |

The three-folder release has **compile and desktop evidence only**. The [full results](docs/results.md) include all 12 memory reports and the earlier hardware logs. Original firmware images and raw channel captures are preserved separately from the source tree.

### Run the checks

Run from the repository root with Python activated, a C++17 compiler, a C11 compiler and a POSIX shell. The build check also needs Arduino CLI and the installed ESP32 core. It uses `arduino-cli` on PATH or the bundled macOS Arduino IDE executable. Set `ARDUINO_CLI` to override its location.

```sh
sh tests/run.sh
sh tests/build.sh
```

The first command checks the shared source files for drift, tests each sketch, compares binary output and exercises both indicators. The second compiles all four modes in isolated temporary directories. Neither opens a serial port.

For the optional cross-check, set `GIGA` and `SLAVE` to the roots of local checkouts at the [pinned revisions](docs/compatibility.md). The test compiles the external code in temporary storage.

```sh
sh tests/cross_protocol.sh "$GIGA" "$SLAVE"
```

## Repository layout

```text
OBC-ESP32-Mirror/
├── Arduino/
│   ├── ESP32_Master_Without_LED/   ESP32_Master_Without_LED.ino, README.md, headers, src/
│   ├── ESP32_Master_Onboard_LED/   ESP32_Master_Onboard_LED.ino, README.md, headers, src/
│   └── ESP32_Master_RGB_LED/       ESP32_Master_RGB_LED.ino, README.md, headers, src/
├── host/                          serial_receiver.py, requirements.txt
├── tests/                         desktop suites, build scripts and Mode A checker
├── docs/
│   ├── compatibility.md            source and protocol comparison
│   ├── wiring.md                   FPGA wiring and bench acceptance
│   ├── onboard-led.md              GPIO2 signals and address codes
│   ├── led-display.md              matrix power, layout and event rendering
│   ├── results.md                  validation scope and resource tables
│   └── validation/                 selected text logs, hashes and CSV
└── README.md
```

Each `src/` contains its own `config.h` and the same core master files. Keep common changes in sync and rerun the suite for all three sketches. The generated input code supports firmware Modes A and D. Captures, build products and local environments are ignored by Git.

## Troubleshooting

| Symptom | What to check |
|---|---|
| Missing port or a busy device | Use a data cable, check the CP2102 port listing, and close Serial Monitor, Serial Plotter or another receiver before reconnecting. |
| Console shows binary data or the receiver waits for READY | Confirm the installed mode and 115200 baud. Use A/B for text or C/D for Python. Press EN for a fresh session if automatic reset fails. |
| Missing or incomplete channel file | Keep the failed session, check `device_stats.txt` if present, correct any reset, short write or overload and retry in a new directory. |
| No LED or unexpected address | Check the selected folder, GPIO2 user LED, startup warnings and the next successful read for the chosen digit. For RGB check DIN, common ground, buffer, supply and row order. |
| STATUS looks empty or READ fails | A zero header for S0 CH0 can also come from a stuck-low line. Probe a nonzero address, check the locked FPGA ID, CS guards and MISO isolation. Stop after an ambiguous READ. |
| Compile fails | Verify the DOIT board and core version, keep the entire sketch folder together, and return RGB paced mode to zero outside A. |
