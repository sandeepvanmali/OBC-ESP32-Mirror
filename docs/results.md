# Verification record

**Scope** — The three independent sketches were compiled and tested on the desktop on 17 December 2026. Physical ESP32 results below come from earlier builds and saved USB captures. No new image was installed during reorganization. Neither the FPGA link nor the RGB panel has a physical pass.

## Current Arduino builds

The [compiler log](validation/build.txt) covers 12 isolated builds using Arduino CLI 1.6.0, Espressif Arduino core 3.3.12 and `esp32:esp32:esp32doit-devkit-v1:UploadSpeed=115200`. Each pair is **flash / static RAM in bytes**. The build limits were 1,310,720 and 327,680 bytes. The FIFO allocation, task stacks and other dynamic memory are outside the static RAM column.

| Sketch | A · default settings | B | C · one slave | D |
|---|---:|---:|---:|---:|
| Without LED | 278,536 / 23,156 | 280,600 / 22,964 | 282,804 / 22,876 | 280,112 / 23,068 |
| Onboard LED | 280,388 / 23,244 | 281,624 / 23,012 | 283,948 / 22,948 | 281,436 / 23,140 |
| RGB LED | 296,557 / 25,652 | 298,665 / 25,460 | 300,669 / 25,388 | 297,985 / 25,580 |

Mode A uses the defaults committed in each sketch. B, C and D override only `OBC_MODE`. The onboard address command is enabled only for A. RGB uses live snapshots. See [build script](../tests/build.sh) and [reproduction instructions](../README.md).

## Current desktop checks

| Check | Observed result |
|---|---|
| [Regression suite](validation/regression.txt) | All three sketch profiles passed the scheduler, ring, error, backpressure and protocol suites and nine Python tests per profile. |
| Mode A vs original GIGA | 100 cycles, 716 records and 158,791 verified payload bytes. GIGA reported 160,519 generated, 1,728 remaining at the sources, zero queued at the master and zero unaccounted bytes. |
| Concurrent FIFO | Each profile passed 20,000 records and 23,532,035 wire bytes with short writes and ring wrap. |
| Mode D | All profiles produced identical compact records, 17 records carrying 148,246 bytes. The receiver verified all 16 channel files and the CSV. |
| Indications | Onboard commands disabled and enabled, all address codes, rollover, idle and fault behaviour. RGB live and paced, straight and serpentine, all 16 addresses, event queue and RMT symbols. |
| [Cross-implementation suite](validation/cross.txt) | GIGA and each mirror codec linked separately to the slave C sources. Each passed 16 addresses × 11 occupancies and 80 malformed requests. The slave's native controller, SPI4 and input tests passed including all 16 transport masks. |

The cross-check uses 0, 1, 63, 127, 128, 255, 256, 528, 10,240, 65,535 and 65,536 as **occupancies**. Direct READ accepts only 1–65,535. These tests exercise software models of peripheral behaviour. They cannot qualify pin timing, MISO isolation or throughput.

## Earlier physical ESP32 tests

On 16 December 2026 the baseline `b59f7dd` ran on a classic ESP32-D0WD-V3 revision 3.1 with 4 MB flash. The CP2102 USB bridge appeared as `/dev/cu.usbserial-0001` on the test Mac. All serial sessions used 115200 baud, 8N1. Modes A and D produced source data internally.

### Mode A · original scheduler and onboard build

| Cycle | Successful | Failed | Payload bytes | Cumulative bytes |
|---:|---:|---:|---:|---:|
| 1 | 7 | 0 | 4906 | 4906 |
| 2 | 7 | 0 | 1560 | 6466 |
| 3 | 12 | 0 | 1925 | 8391 |
| 4 | 6 | 0 | 1408 | 9799 |
| 5 | 7 | 0 | 1536 | 11335 |
| **Total** | **39** | **0** | **11335** | |

All five cycles passed the on-board byte comparison. The physical serial log's ordered selections, requested lengths and normal/residual classifications matched the first five cycles of the original GIGA desktop executable. S0 CH1, S1 CH2 and S3 CH1 flushed 64, 32 and 16 bytes on observation 3. These IDs are zero-based.

The [original Mode A capture](validation/baseline-a.txt) reported 330,200 bytes free before setup, 252,372 after initialization and 225,556 minimum. Peak committed FIFO usage was 4,927 bytes.

The subsequent [onboard capture](validation/onboard-a.txt) from the DOIT LED work recorded in `d139e30` produced the same 136 lines after normalizing heap values. Free heap was 252,236 bytes and minimum heap 225,468. In [cycle 6](validation/onboard-address.txt) the firmware reported `LED cycle=6 S1 CH3 long=2 short=4` and the board owner observed two long and four short flashes. Other codes were tested in software. See the [onboard guide](onboard-led.md).

### Mode D · original USB-UART build

Two completed captures, `20261216_193437` and `20261216_193635`, were separately checked using the receiver's `verify_saved` function. Reconstructing the records in CSV order from each capture produced an exact match with the 148,297-byte desktop reference. The following values describe one session. They are not added across runs.

| Measurement | Observed |
|---|---:|
| Complete records | 17 |
| Verified payload bytes | 148246 |
| Record header bytes | 51 |
| Binary wire bytes, excluding session lines | 148297 |
| Per-channel files verified | 16 |
| CSV data rows verified | 17 |
| Free heap at report | 246900 B |
| Minimum free heap | 225300 B |
| Peak committed master FIFO | 71337 / 73728 B |
| FIFO space waits | 2 |
| Minimum unused worker stack | 3584 B |
| Firmware fault code | 0 |

See the [channel verification report](validation/baseline-d.md), [transfer log](validation/baseline-d.csv), [device counters](validation/baseline-d-stats.txt) and [file hashes](validation/baseline-d-sha256.txt). The 65,536-byte file `S3_CH2.bin` combines 65,535 bytes from record 7 with the final byte in record 17. The SHA-256 check was performed offline. No digest is transmitted in the packet.

The separate archive retains the raw binary channel files, previous images and incomplete attempts. An earlier incomplete console log and a rejected boot-text handshake are excluded from the totals. Host timestamps include USB buffering and do not measure SPI latency. Physical integration still requires [one-board qualification and isolated MISO testing](wiring.md).
