# Arty A7-100T integration and qualification

**Start with one Arty, ID 0. Keep the other MISO lines disconnected.** The current hardware routes SPI4 data out without a deselect-controlled output enable. All procedures below are pending physical qualification. Modes A and D require no FPGA wiring.

## ESP32 to SPI4

Power down before wiring. Use 3.3 V logic, short leads and common ground. Power each board through its own USB connection. Leave the power rails separate. Keep CS high during reset and configuration, including when the ESP32 pins float. Verify a suitable pull-up to the local 3.3 V rail on the bench. Keep SCK low at idle.

| Classic ESP32 | Direction | Arty Pmod contact | FPGA package pin | Top-level port |
|---|---|---|---|---|
| GPIO23 | → | JD7 | E2 | `MOSI_4` |
| GPIO19 | ← | JD8 | D2 | `MISO_4` |
| GPIO18 | → | JD9 | H2 | `SCK_4` |
| GPIO25, address 0 | → | JD10 | G2 | `spisel_4` active low |
| GND | common | JD11 or JD5 | — | Ground |

JD6 and JD12 are power. Leave them disconnected. JD1–JD4 belong to OBC channel 3. Check the pin-1 marking before attaching probes. The [Digilent board XDC](https://raw.githubusercontent.com/Digilent/digilent-xdc/master/Arty-A7-100-Master.xdc) maps package coordinates to schematic contact numbers, e.g. `jd[4]` is physical JD7. See the [Arty Rev E.2 schematic, sheets 1 and 3](https://digilent.com/reference/_media/programmable-logic/arty-a7/arty-a7-e2-sch.pdf) and confirm the revision in hand.

The installed Arduino-ESP32 3.3.12 `variants/esp32/pins_arduino.h` assigns SCK/MOSI/MISO to 18/23/19. Use software-controlled CS pins. GPIO25, 26, 27 and 32 are outputs on the [classic Espressif DevKitC reference](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32/esp32-devkitc/user_guide.html#header-block). Confirm GPIO labels, exposure and any other loads on the particular carrier. A USB bridge or chip ID alone cannot verify the carrier layout.

### Evidence for the wiring

At [major_slave 9c58441](https://github.com/VISHALN1509/major_slave/tree/9c58441161685ca151bf2cdaca14465ab2193fea), `SLAVE/project_1.xpr` selects [slave_constraints.xdc](https://github.com/VISHALN1509/major_slave/blob/9c58441161685ca151bf2cdaca14465ab2193fea/SLAVE/project_1.srcs/constrs_1/new/slave_constraints.xdc#L1-L30) and disables the external `constraints_slave_updated.xdc`. The implemented pin report `SLAVE/project_1.runs/impl_1/slave_wrapper_io_placed.rpt` agrees with these LVCMOS33 assignments. The bitstream in `slave_coding/SLAVE_PLATFORM/hw/slave_rgb_256KB.xsa`, the application bitstream and the implementation bitstream all have SHA-256 `47b6803203cbf2e98f9e28a76a1961ad7c1eb7ffcfa457645018ab6967546a80`. The application ELF must be supplied or built separately from that reference. Record its actual hash.

## OBC inputs and board identity

Use an independent pattern source with common ground. For UART connect its 3.3 V logic TX to the selected RX below at 115200 8N1, idle high. For SPI connect source MOSI, SCK and active-low CS, mode 0, 8-bit MSB first. Leave the listed OBC MISO outputs open for receive-only tests. Hold unused inputs at valid idle levels so noise cannot create phantom bytes.

| Channel | UART RX | SPI MOSI | SPI MISO | SPI SCK | SPI CS |
|---|---|---|---|---|---|
| 0 | CK_IO4 / R12 | CK_IO0 / V15 | CK_IO1 / U16 | CK_IO2 / P14 | CK_IO3 / T11 |
| 1 | CK_IO6 / T15 | JA1 / G13 | JA2 / B11 | JA3 / A11 | JA4 / D12 |
| 2 | CK_IO8 / N15 | JA7 / D13 | JA8 / B18 | JA9 / A18 | JA10 / K16 |
| 3 | CK_IO10 / V17 | JD1 / D4 | JD2 / D3 | JD3 / F4 | JD4 / F3 |

1. Keep all sources idle and SPI4 deselected. Open the Arty's own USB UART4 debug console at 115200 8N1. It is separate from both the ESP32 capture port and OBC inputs.
2. Set SW0–SW3 low for UART or high for SPI independently per channel. From before reset through the complete `Ready\r\n` marker hold no buttons for ID 0, BTN0 for ID 1, BTN1 for ID 2 or both for ID 3. BTN2 or BTN3 at startup invalidates the address. Run the matched bitstream and MicroBlaze ELF following the [slave launch guide](https://github.com/VISHALN1509/major_slave/blob/9c58441161685ca151bf2cdaca14465ab2193fea/slave_coding/SLAVE_Application/STANDALONE_FPGA_TEST.md). Check the locked ID and channel protocols, then release the buttons. Repeat after each reset.
3. Address stays locked. To switch a channel, stop both senders, complete the last byte and release CS. Toggle SWn and wait for the firmware to drain pending inputs and accept the change. Hold BTN3 after startup to check the active protocol, blue for SPI and purple for UART. A switch change leaves the channel ring intact.

## Stage 6 · one FPGA in Mode B

Use a fresh session with empty rings and ID 0. Enter the following single-character commands in the **ESP32 serial monitor** at 115200, with line endings disabled. Keep the acquisition sources paused during diagnostic reads.

1. Send `s`. Require valid zero occupancy for all four channels. Send `i` to check wrong-address STATUS on the isolated board. Expect ACK_INVALID with the locked ID and zero length, then confirm unchanged occupancy. An all-zero response to address 0/channel 0 alone cannot establish that a slave is present.
2. Connect the separate UART pattern adapter TX to CK_IO4 with SW0 low. In **Terminal**, using the Python environment with pyserial, replace the example path with the adapter's verified port. This command sends 256 raw bytes. Never use the ESP32 or Arty console port as the injector.

```sh
python3 - /dev/cu.REPLACE_WITH_INJECTOR <<'PY'
import sys, serial
slave, channel, start, count = 0, 0, 0, 256
data = bytes((p ^ (p >> 8) ^ (p >> 16) ^ (p >> 24) ^
              (61 * slave + 17 * channel)) & 255
             for p in range(start, start + count))
with serial.Serial(sys.argv[1], 115200, write_timeout=10) as port:
    if port.write(data) != len(data):
        raise SystemExit("Short injector write")
    port.flush()
PY
```

3. After injection settles, send `s`. Only CH0 should report 256. Send `0` once, then `s`. Require 256 matching bytes and zero left. On the analyzer, expect STATUS `00` → `00 01 00` and READ `04 01 00` → `00 01 00` plus bytes `00` through `ff`. Keep CS asserted for the entire reply and clock zero MOSI bytes. Stop on a mismatch or uncertain commit. Inspect the waveform and counters before restarting from known state.
4. Repeat on CH1–CH3 using the corresponding input, Python `channel` and digit. Advance `start` by bytes previously sent to that channel, or reset both endpoints to restart at zero. Exercise 1, 127, 128, 528, 10240 and 65535 bytes and wraparound. A full 65536-byte ring reports 65535. With ingress paused the first complete READ leaves exactly one byte. Confirm that byte with another STATUS and a separate READ.

### Timing acceptance

Probe CS, SCK, MOSI and MISO on the Arty. Capture both phases at 1 MHz and record the minimum CS-fall to first SCK, last SCK to CS-rise, CS-high to the next assertion, and time to valid first reply data. Include short commands, long responses, retries and abort recovery. Initial 50 µs guards are provisional. The [slave timing contract](https://github.com/VISHALN1509/major_slave/blob/9c58441161685ca151bf2cdaca14465ab2193fea/slave_coding/SLAVE_Application/MASTER_TIMING_CONTRACT.md) requires the polling loop to see CS low with RX still empty on **both** phases. High time must cover draining, finalization, response preload or recovery. A clean-looking reply can leave the same bytes reserved then released without consumption if the start was missed. Check post-READ occupancy and committed counters.

Repeat under concurrent OBC load with identifiable nonzero response headers. Vary one guard at a time and document the shortest reliably passing spacing and chosen margin. A trace bounds external readiness. Exact internal preload time requires additional instrumentation. At 1 MHz the 256-byte FIFO spans 2.048 ms at continuous clocking. A full RX drain can take eight 32-byte service visits. Verify zero unexpected abort, overrun and underrun events. The XSA uses `C_SCK_RATIO=4` and the routed report lists 29 inputs and 22 outputs without delay constraints. Internal timing closure cannot qualify the external interface.

## Stage 7 · shared bus blocked by current output wiring

The [block design](https://github.com/VISHALN1509/major_slave/blob/9c58441161685ca151bf2cdaca14465ab2193fea/SLAVE/project_1.srcs/sources_1/bd/slave/slave.bd#L2878-L2883) connects `axi_quad_spi_4/io1_o` directly to `MISO_4`. The XSA's `slave.hwh` leaves `io1_t` unconnected. Generated `synth/slave.v` and `hdl/slave_wrapper.v` expose an output. The placed utilization report lists 22 OBUF and no OBUFT or IOBUF. Treat JD8 as driven even with CS high. The Pmod series resistors cannot select a bus driver.

Keep each output isolated. Inspect the deselected level on one powered board at a time with independent weak pull-up and pull-down tests. Require approved external multiplexing or a separately approved and verified output-enable design before combining boards. Confirm isolation on each path, during reset and between selections. Only after that and Stage 6 success, use common MOSI and SCK, the isolated return path and one JD10 per board, GPIO25/26/27/32 for IDs 0/1/2/3 respectively. Verify one active CS at a time, then qualify each address and all 16 channels in Mode C.

## Stage 8 · reduced-rate capture

Begin with a known low aggregate load, e.g. 1000 payload bytes/s in timed bursts across the active channels. Increase only while the measured record rate fits `payload bytes/s + 3 × records/s < 11520`, allowing operating margin. Stop ingress and allow the residuals and UART queue to drain. Record elapsed time, generated and host bytes per channel, binary comparison, CSV totals and peak master FIFO usage where available. Stop SPI activity before halting the MicroBlaze for debugger snapshots.

From a fresh run check each `channels[n]` for `stored = committed + (uint32_t)(head - tail)`, `peak` and `dropped`. Compare `stats[n].received` to `stored + dropped`, source counts to received counts, and committed bytes to host files. Inspect `stats[n]` for input errors and record `spi4_aborts`, `spi4_overruns`, `spi4_underruns` and `invalid_requests` separately. A deliberate invalid-address probe increments the last counter. Ring drops exclude losses upstream of the ring. Equal totals alone cannot exclude duplication or corruption.
