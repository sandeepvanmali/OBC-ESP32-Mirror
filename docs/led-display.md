# Master activity display · ESP32 and 16 WS2812B pixels

**The board runs the original Mode A.** Baseline `b59f7dd` passed physical ESP32 tests in Modes A and D with simulated FPGA inputs. The optional display on `feature/master-led-visualization` is off by default. Its firmware has been compiled and tested on the Mac only. Physical LED behaviour, SPI timing with the display active and communication with an FPGA remain unverified.

## Show the guide now, without changing firmware

1. In Arduino IDE select **ESP32 Dev Module**, **Tools → Port → /dev/cu.usbserial-0001** and **Tools → Serial Monitor → 115200 baud**, no line ending. If the adapter has reconnected, check the CP2102 port first. Leave the receiver closed. Press **EN** once to restart the installed Mode A.
2. In cycle 1 show `S2 CH1 occupancy=128` and `READ=128 NORMAL`. The boundary counts. The whole pass selects seven transfers and 4,906 bytes.
3. Follow `S0 CH1` at 64 bytes through `equal=1`, `2` and `3`. Cycle 3 selects `READ=64 RESIDUAL`. It also selects 32 bytes from S1 CH2 and 16 from S3 CH1. Five cycles in the saved physical trace total 39 successful reads, zero failures and 11,335 bytes. Heap values depend on the build.
4. Show the saved Mode D CSV and channel files. Its real USB-UART capture carried 148,246 payload bytes in 17 records. File names count from one, so logical S2 CH1 is `S3_CH2.bin`. The receiver needs D firmware to run again. Leave A installed for this walkthrough.

**Suggested narration**

> The master polls sixteen addresses in slave and channel order. Once it has a valid snapshot, it selects every channel at or above 128 bytes and any smaller remainder that has stayed the same for three observations. It reserves FIFO space before each READ and finishes the selected reads before polling again. The optional display follows those decisions. In capture modes the UART worker sends a packed header, a two-byte length and the payload at 115200 baud. We verified the ESP32 scheduler and USB delivery using generated inputs. Testing the FPGA bus and the LEDs on hardware comes next.

## Read the matrix

View the panel with pixel 0 at top left, DIN feeding row 0 left to right. Rows are slave IDs, columns are channel IDs. Logical index = `4 * slave_id + channel_id`. Each cell lists **straight / serpentine** physical indices. Serpentine reverses rows 1 and 3 only.

| Slave | CH0 | CH1 | CH2 | CH3 |
|---|---:|---:|---:|---:|
| S0 | 0 / 0 | 1 / 1 | 2 / 2 | 3 / 3 |
| S1 | 4 / 7 | 5 / 6 | 6 / 5 | 7 / 4 |
| S2 | 8 / 8 | 9 / 9 | 10 / 10 | 11 / 11 |
| S3 | 12 / 15 | 13 / 14 | 14 / 13 | 15 / 12 |

| Light | What happened |
|---|---|
| Off | Empty, idle or no current indication. A large STATUS alone cannot show selection. |
| Blue | The master started a STATUS request for this address. |
| Yellow | STATUS reported 1–127 bytes awaiting a decision. |
| Green, steady | The scheduler selected the normal flush of at least 128 bytes. |
| Purple | The third equal, nonempty observation selected a residual flush. |
| Cyan | The FIFO reservation succeeded and the master started the READ. |
| Two short green pulses | The READ callback returned the requested byte count. In B, the diagnostic data and follow-up STATUS also passed. |
| Red until reset | STATUS failed after retries, the transfer failed or verification found a mismatch. A UART failure marks all active addresses. |

A successful READ indicates local completion. For end-to-end delivery use the receiver's byte checks. Only the single master arbitrates these requests. The display shows its poll, selection and service order. It cannot establish FPGA commitment or actual chip-select timing.

## Wiring the optional 4 × 4 display

**Physical LED verification is pending.** The classic ESP32 Dev Module has a free output on **GPIO33** in this project. `Arduino/ESP32_SPI_MASTER/esp32_io.h` uses GPIO18/19/23 for SCLK/MISO/MOSI and GPIO25/26/27/32 for chip selects 0–3. UART0 uses GPIO1/3 for TX/RX. Check your board's IO33 label and confirm that a 32 kHz crystal or another peripheral does not occupy it. See [Espressif's header table](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32/esp32-devkitc/user_guide.html#header-block).

Keep the ESP32 on USB power. Use a separate regulated **5 V, 2 A** supply for the matrix and buffer. The [Adafruit power estimate](https://learn.adafruit.com/adafruit-neopixel-uberguide/powering-neopixels) gives 16 × 60 mA = **0.96 A** for planning at full white. Check the actual panel rating and allow headroom. Keep external +5 V isolated from ESP32 VIN, USB and GPIO. Share ground.

Disconnect both supplies before wiring. Locate pin 1 on the [TI SN74AHCT125N, 14-pin PDIP](https://www.ti.com/lit/ds/symlink/sn74ahct125.pdf#page=3). This buffer accepts 3.3 V logic and drives the first pixel at 5 V logic levels.

| Connection | Wiring |
| --- | --- |
| Ground first | Join external negative, matrix GND, ESP32 GND, buffer pin 7 (GND) and pin 1 (active-low enable). |
| External +5 V | Feed matrix +5 V directly and buffer pin 14 (VCC). Fit a 0.1 µF ceramic capacitor close to pins 14 and 7, across them. |
| Matrix supply | Fit a 1,000 µF, 10 V electrolytic at the matrix power input, positive to +5 V and negative to GND. |
| Signal in | Connect GPIO33 to pin 2 (1A). A 10 kΩ pull-down from pin 2 to GND holds the line low during ESP32 reset. |
| Signal out | Run pin 3 (1Y) through 330 Ω to the first pixel's **DIN**. Place the resistor near DIN, keep the wire short alongside ground and leave the last DOUT open. |
| Unused gates | Tie pins 4, 10, 13 to +5 V and pins 5, 9, 12 to GND. Leave pins 6, 8, 11 open. |

Check polarity and the panel's data direction. Power the matrix and buffer first, then connect ESP32 USB. Reverse that order for shutdown and disconnect ground last. See [Adafruit's wiring guidance](https://learn.adafruit.com/adafruit-neopixel-uberguide/best-practices).

For a [Worldsemi WS2812B-V5/W](https://www.world-semi.com/web/userfiles/productfile/WS2812B_V5WDatasheet_V6.1_EN.pdf#page=3), check for 24 bits per pixel in GRB order, most significant bit first. At DIN, a zero needs 220–380 ns high, a one needs 580–1,000 ns high, and either needs 580–1,000 ns low. The reset interval must exceed 280 µs low. Check the timing and colour order against the fitted LED revision before relying on the display.

## Build the paced demonstration on the Mac

With the supplies disconnected, confirm the panel wiring before choosing the layout. The following block only **compiles**. It uses the installed Arduino-ESP32 3.3.12 RMT driver. Set `SNAKE=0` for straight rows or `1` for a serpentine panel. Verify the active branch before compiling.

```sh
cd "$HOME/Documents/GitHub/OBC-ESP32-Mirror"
git branch --show-current
CLI="/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli"
BOARD=esp32:esp32:esp32:UploadSpeed=115200
SKETCH=Arduino/ESP32_SPI_MASTER
SNAKE=1
BUILD="$(mktemp -d)/A-led"
FLAGS="-DOBC_MODE=MODE_A -DOBC_LEDS=1 -DOBC_LED_DEMO=1 -DOBC_LED_SERPENTINE=$SNAKE"
"$CLI" compile -b "$BOARD" --warnings all --build-path "$BUILD" \
  --build-property "compiler.cpp.extra_flags=$FLAGS" "$SKETCH"
```

**Stop here until a new upload is approved.** The previous approval covered the original A image only. After approval, check that compilation succeeded, close Serial Monitor, confirm the USB identity and wiring, and run the following in the same Terminal. This command replaces the installed image. Arduino IDE's normal Upload button recompiles with the source defaults and loses these CLI overrides.

```sh
"$CLI" upload -b "$BOARD" -p /dev/cu.usbserial-0001 --input-dir "$BUILD" "$SKETCH"
```

Open Serial Monitor at 115200, no line ending, and press EN once. If startup says `LED display unavailable`, stop the display demonstration and check configuration. Follow blue across the first row. Show S2 CH1 changing from normal selection to READ and the success pulses. Then point out S0 CH1 at 64 bytes. Its third equal observation selects purple before cyan and the double green pulse. With the defaults the first three displayed passes take about 24 seconds in the software trace. Serial output runs ahead. Reset to replay the opening passes.

### Adjust the build

Use these compiler flags or change their defaults in `Arduino/ESP32_SPI_MASTER/src/config.h`. Use a fresh build directory for each profile. Select **Core Debug Level → None** for binary capture.

| Flag | Default | Meaning |
|---|---:|---|
| `OBC_LEDS` | 0 | 0 compiles out the renderer and task. 1 enables live snapshots in A–D. |
| `OBC_LED_DEMO` | 0 | 1 selects the slower event trace in A only, with LEDs enabled. |
| `OBC_LED_SERPENTINE` | 0 | 1 reverses alternate physical rows. |
| `OBC_LED_BRIGHTNESS` | 32 | Peak component value, 0–255. Start low. |
| `OBC_LED_HZ` | 50 | Target 10–100 Hz. Frame interval rounds up to whole milliseconds. |
| `OBC_LED_EVENT_MS` | 160 | Poll and success indication or trace step. Choose at least four frame intervals, at most 2,000 ms. |

For an A/B performance comparison use the same mode and workload, `OBC_LED_DEMO=0`, then compare builds with `OBC_LEDS=0` and `1`. For a future approved physical Mode D comparison check all files, transfer order, waits, peak FIFO, minimum heap and worker stack. Collect new captures in separate directories.

## How the display stays separate

* The Arduino loop is the only producer. `src/master_fsm.cpp` marks the cycle boundary. `src/scheduler.cpp` records actual polls, observed occupancy, decisions and results. `ESP32_SPI_MASTER.ino` marks READ after reservation and covers B's direct diagnostics. B never invents arbitration. A and D simulate four sources, B targets ID 0, C uses its configured active count.
* `src/activity.cpp` holds the live state in 16 atomic words, including counters for short polls and completions. The renderer samples the newest state. Fast phases can merge or be missed. In paced A, a 256-entry single-producer, single-consumer queue reserves space for a whole cycle of at most 80 events. If space runs low, it skips a later cycle at its start. Three worst-case cycles fit. Faults bypass the queue. Playback can lag, while the scheduler keeps the original Mode A pacing.
* `activity_rmt.h` creates a separate idle-priority task on core 0 after the FIFO and any priority-1 UART worker. Only that display task waits for the next frame. `src/ws2812.h` encodes 384 data bits and a 300 µs low latch at 20 MHz. Each 1.25 µs bit uses 300/950 ns or 650/600 ns high/low. Seven classic ESP32 RMT blocks fit one frame. The worker checks completion before reusing the 1,540-byte symbol buffer and uses [asynchronous RMT transmission](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/rmt.html).
* The worker never writes to Serial. Startup failure is reported before the binary handshake. A failed asynchronous write suspends only the display, which can leave a stale frame. The scheduler, SPI transactions and UART path gain no delays. The 73,728-byte FIFO, compact CRC-free records, 1 MHz SPI, 115200 8N1 and scheduling rules are unchanged.

## Validation · 17 December 2026

All ten Arduino CLI builds completed for the classic ESP32 Dev Module on core 3.3.12 with warnings enabled. Numbers below are compiler reports in **bytes**. The normal C builds target one slave. The four-slave C compile with the isolation flag and LEDs enabled used 300,645 flash and 25,388 static RAM. Keep FPGA MISO lines separate until isolation has actually been established.

| Mode | Off flash | Off static RAM | Live flash | Live static RAM |
|---|---:|---:|---:|---:|
| A | 278,504 | 23,156 | 296,525 | 25,652 |
| B | 280,568 | 22,964 | 298,633 | 25,460 |
| C | 282,772 | 22,876 | 300,637 | 25,388 |
| D | 280,080 | 23,068 | 297,953 | 25,580 |

**Paced A, serpentine** used 296,541 of 1,310,720 flash bytes and 26,060 of 327,680 static RAM bytes. Relative to A off this adds 18,037 flash and 2,904 static RAM. The additional 3,072-byte task stack, task metadata, RMT allocations and runtime heap margin require a physical run for measurement. The static figures exclude the existing dynamically allocated FIFO. Symbol inspection confirmed the display worker, renderer and asynchronous RMT write are absent from all four disabled binaries.

| Check | Outcome |
|---|---|
| `sh OBC_PC_TEST/run.sh` | Both configurations passed. Each completed 100 A cycles, 716 records and 158,791 verified bytes, a 20,000-record concurrent FIFO test, SPI rejection and backpressure cases, and nine Python tests. D wire bytes matched across configurations. |
| `OBC_PC_TEST/activity_test.cpp` | Both layouts and both views passed. Checked every address, thresholds, colour transitions, error latch, full queue, timer rollover, brightness, event duration and all 385 RMT symbols. |
| `sh OBC_PC_TEST/cross_protocol.sh "$GIGA" "$SLAVE"` | GIGA and both ESP32 codec builds each passed 16 addresses × 11 occupancies and 80 invalid requests against the pinned slave C code. The slave's native suites and original GIGA checks passed. Use the reference roots in the repository README. |
| AddressSanitizer and UndefinedBehaviorSanitizer | Native regressions passed with LEDs off, live and paced. The enabled renderer tests passed under both sanitizers. |
| Supplemental desktop sketch test | Mock Arduino, UART, task and RMT interfaces exercised the actual sketch. Off, live and paced A matched the physical log for five cycles except hardware heap values. The serpentine pulse decoder matched 1,928 frames for 241 events. |
| Mode D desktop sketch test | LEDs off, LEDs on, simulated initialization failure and simulated transmission failure each reproduced all 148,297 wire bytes reconstructed from the 19:36:35 physical capture. No extra text appeared inside the records. |

Mode D wire SHA-256 was `ca97f5fdfebfb746629166e1a1eb82535963c8a5232ffa3733e7e160cb81c3c8`. These desktop checks cannot measure real-time scheduling jitter, electrical levels or panel orientation. Compare the original [source compatibility matrix](compatibility.md), [bench results](results.md) and [FPGA wiring cautions](wiring.md) before hardware work.

## Recovery

Local `main` still points to `b59f7dde26a061aaf2920195ce36994ea93711ae`. To recover the original source without changing the active branch, run the following from the project root.

```sh
ORIGINAL="$(mktemp -d)"
git archive b59f7dd | tar -x -C "$ORIGINAL"
printf '%s\n' "$ORIGINAL"
```

Use the saved original A or D build images and checksums for an exact restoration. Recompiling this feature branch with the flag off disables the display but produces a separate build. Replacing the installed image requires approval.
