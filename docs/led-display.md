# RGB activity display · 16 WS2812B pixels

The [RGB sketch](../Arduino/ESP32_Master_RGB_LED/README.md) enables GPIO33 and live snapshots by default. The matrix has passed build and software checks only. Its physical wiring, timing and colours still require a bench test.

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

**Physical LED verification is pending.** The DOIT ESP32 DEVKIT V1 has a free output on **GPIO33** in this project. `Arduino/ESP32_Master_RGB_LED/esp32_io.h` uses GPIO18/19/23 for SCLK/MISO/MOSI and GPIO25/26/27/32 for chip selects 0–3. UART0 uses GPIO1/3 for TX/RX. Check your board's IO33 label and confirm that a 32 kHz crystal or another peripheral does not occupy it. See [Espressif's header table](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32/esp32-devkitc/user_guide.html#header-block).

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

## Demonstrate selection in Mode A

Follow the [Arduino IDE steps](../README.md) with the RGB sketch. For slower indication, set `OBC_LED_DEMO` to `1` in [src/config.h](../Arduino/ESP32_Master_RGB_LED/src/config.h) before compiling. Select the physical layout and confirm the wiring before installing a build. Use Serial Monitor at 115200, no line ending, and press EN. If startup says `LED display unavailable`, check initialization and wiring before the demonstration.

Follow blue across the first row. S2 CH1 is selected for a normal flush at 128 bytes in cycle 1. It changes from green to cyan and then pulses green. S0 CH1 waits at 64 bytes. Its third equal observation in cycle 3 selects purple before the read and success indications. In the paced view the console can run ahead of the panel. Reset to repeat the first passes.

### Adjust the build

Use these compiler flags or change their defaults in `Arduino/ESP32_Master_RGB_LED/src/config.h`. Use a fresh build directory for each profile. Select **Core Debug Level → None** for binary capture.

| Flag | Default | Meaning |
|---|---:|---|
| `OBC_LEDS` | 1 | 0 compiles out the renderer and task. 1 enables live snapshots in A–D. |
| `OBC_LED_DEMO` | 0 | 1 selects the slower event trace in A only, with LEDs enabled. |
| `OBC_LED_SERPENTINE` | 0 | 1 reverses alternate physical rows. |
| `OBC_LED_BRIGHTNESS` | 32 | Peak component value, 0–255. Start low. |
| `OBC_LED_HZ` | 50 | Target 10–100 Hz. Frame interval rounds up to whole milliseconds. |
| `OBC_LED_EVENT_MS` | 160 | Poll and success indication or trace step. Choose at least four frame intervals, at most 2,000 ms. |

For an A/B performance comparison use the same mode and workload, `OBC_LED_DEMO=0`, then compare builds with `OBC_LEDS=0` and `1`. For a physical Mode D comparison check all files, transfer order, waits, peak FIFO, minimum heap and worker stack. Collect new captures in separate directories.

## How the display stays separate

* The Arduino loop is the only producer. `src/master_fsm.cpp` marks the cycle boundary. `src/scheduler.cpp` records actual polls, observed occupancy, decisions and results. `ESP32_Master_RGB_LED.ino` marks READ after reservation and covers B's direct diagnostics. B never invents arbitration. A and D simulate four sources, B targets ID 0, C uses its configured active count.
* `src/activity.cpp` holds the live state in 16 atomic words, including counters for short polls and completions. The renderer samples the newest state. Fast phases can merge or be missed. In paced A, a 256-entry single-producer, single-consumer queue reserves space for a whole cycle of at most 80 events. If space runs low, it skips a later cycle at its start. Three worst-case cycles fit. Faults bypass the queue. Playback can lag, while the scheduler keeps the original Mode A pacing.
* `activity_rmt.h` creates a separate idle-priority task on core 0 after the FIFO and any priority-1 UART worker. Only that display task waits for the next frame. `src/ws2812.h` encodes 384 data bits and a 300 µs low latch at 20 MHz. Each 1.25 µs bit uses 300/950 ns or 650/600 ns high/low. Seven classic ESP32 RMT blocks fit one frame. The worker checks completion before reusing the 1,540-byte symbol buffer and uses [asynchronous RMT transmission](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/rmt.html).
* The worker never writes to Serial. Startup failure is reported before the binary handshake. A failed asynchronous write suspends only the display, which can leave a stale frame. The scheduler, SPI transactions and UART path gain no delays. The 73,728-byte FIFO, compact CRC-free records, 1 MHz SPI, 115200 8N1 and scheduling rules are unchanged.

## Software evidence

The earlier `b107e2c` desktop harness decoded 1,928 frames covering 241 events. The new [renderer tests](../tests/activity_test.cpp) exercise all addresses in both layouts, colour transitions, queue capacity, faults, timing, brightness and symbol encoding. The [validation report](results.md) distinguishes CPU tests from hardware results. Hardware jitter, power integrity, panel order and operation under physical FPGA load remain open.
