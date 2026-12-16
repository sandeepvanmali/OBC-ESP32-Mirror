# ESP32 mirror validation · 16 December 2026

**Physical ESP32 and USB-UART tests passed.** The two hardware tests used internal FPGA data. No physical FPGA, Arty return-path isolation or continuous OBC load was tested.

## Physical setup and uploads

The Mac identified a CP2102 USB-to-UART bridge, VID:PID 10C4:EA60, on `/dev/cu.usbserial-0001`. Before programming, esptool 5.3.1 identified a classic ESP32-D0WD-V3 revision 3.1, dual core at 240 MHz, 40 MHz crystal and 4 MB flash. The device identity matched between A and D. Esptool verified the four flash writes in each upload. Both uploads and the runtime serial connection used 115200 baud. D was the last firmware written.

The project sandbox could enumerate the port but could not set its baud rate. The project owner launched the prepared verification script in macOS Terminal. The physical measurements below come from the files it recorded. Each accepted session was checked again against the desktop data.

The installed classic ESP32 board variant and GPIO capabilities agree with the proposed pin mapping. USB identification cannot establish the particular carrier's header wiring. Physical pin continuity and SPI signaling remain to be checked.

## Stage 4 · Mode A on the ESP32

| Cycle | Successful | Failed | Payload bytes | Cumulative bytes |
|---:|---:|---:|---:|---:|
| 1 | 7 | 0 | 4906 | 4906 |
| 2 | 7 | 0 | 1560 | 6466 |
| 3 | 12 | 0 | 1925 | 8391 |
| 4 | 6 | 0 | 1408 | 9799 |
| 5 | 7 | 0 | 1536 | 11335 |
| **Total** | **39** | **0** | **11335** | |

All five cycles passed the on-board byte comparison. The physical serial log's ordered selections, requested lengths and normal/residual classifications matched the first five cycles of the original GIGA desktop executable. S0 CH1, S1 CH2 and S3 CH1 flushed 64, 32 and 16 bytes on observation 3. These IDs are zero-based.

Free heap measured 330200 bytes before setup allocation and 252372 after initialization, a net decrease of 77828 bytes including the 73728-byte FIFO and other runtime costs. The reported minimum free heap was 225556 bytes. Peak committed FIFO occupancy was 4927 bytes.

The first monitor connection contained repeated line fragments and failed the consistency checks. It was excluded. The accepted log was captured after holding EN low via RTS, draining the serial input and starting from the boot banner.

## Stage 5 · Mode D through the CP2102 and pyserial

The first D handshake encountered ESP32 boot text after READY. The receiver rejected the session with zero accepted records. A fresh reset and handshake succeeded. Only the completed session contributes to the totals. The channel data came from the internal simulation, while the FIFO, FreeRTOS worker, UART, USB bridge, serial port, pyserial receiver and disk files were real.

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

| File group | CH1 | CH2 | CH3 | CH4 |
|---|---:|---:|---:|---:|
| S1 | 1 | 63 | 127 | 128 |
| S2 | 255 | 256 | 528 | 10240 |
| S3 | 65535 | 65536 | 129 | 257 |
| S4 | 1024 | 7 | 4096 | 64 |

File IDs are one-based. `S3_CH2.bin` contains 65535 bytes followed by one residual byte, recorded at offsets 0 and 65535 in rows 7 and 17. The device and receiver totals agreed. Every saved byte matched the expected sequence. For zero-based slave s, channel c and channel byte offset p, the expected byte is the low eight bits of `p ^ (p >> 8) ^ (p >> 16) ^ (p >> 24) ^ (61*s + 17*c)`.

The CSV was also used to reconstruct the full binary stream from the saved files. The reconstruction equaled the desktop C++ wire image byte for byte. Both had SHA-256 `ca97f5fdfebfb746629166e1a1eb82535963c8a5232ffa3733e7e160cb81c3c8`. This is an offline check, with no digest on the wire. CSV times are host observations subject to USB buffering. They cannot measure SPI timing or demonstrate sustained source throughput.

## Stage 3 · desktop results

- Production C++ and nine Python tests passed, including a second native build with AddressSanitizer and UndefinedBehaviorSanitizer. The two-thread stress test verified 20000 queued records and 23532035 bytes with short writes, zero returns and repeated ring wrap.
- Compared 100 Mode A cycles against GIGA `OBC_PC_TEST/pc_main.cpp`. Both verified 716 records and 158791 payload bytes, with 4927 bytes peak master usage. GIGA reported 160519 generated, 1728 remaining on simulated slaves and zero unaccounted bytes.
- Linked the original and mirror C++ codecs separately with the actual slave's C protocol and ring sources. Each passed 176 exchanges and 80 rejection cases. Sizes were 0, 1, 63, 127, 128, 255, 256, 528, 10240, 65535 and 65536 across all 16 addresses. Zero and 65536 are occupancy cases, never legal direct READ lengths.
- The slave controller, modeled SPI4 and OBC tests passed, including all 16 transport masks, aborted and split frames, tail retention and maximum READ. The script uses the tracked BSP headers because the export directory named by the upstream PowerShell script is missing.
- Verified one- and four-board scheduling, residual changes and resets, capacity before CS, malformed responses, UART stalls and time rollover. Compiling four-board C without the isolation declaration failed as intended.

## ESP32 target builds

Arduino CLI 1.6.0 and Arduino-ESP32 3.3.12, `esp32:esp32:esp32:UploadSpeed=115200`, warnings enabled. These are linker estimates. Runtime FIFO and task allocations are measured separately above.

| Build | Program bytes | Static RAM bytes | Hardware run |
|---|---:|---:|---|
| A | 278504 | 23156 | Passed |
| B, ID 0 | 280568 | 22964 | Pending FPGA |
| C, one board | 282772 | 22876 | Pending FPGA |
| C, four boards with isolation flag | 282772 | 22876 | Compile check only |
| D | 280080 | 23068 | Passed |

The following SHA-256 values identify the two uploaded application images, excluding bootloader and partitions.

- A `5cf645a1b736684454a160969c6754ea2e3df9f85f58ab72b56cc13aef007fda`
- D `0ac8cd9facf4b63457ffc40cfccb40d2ea86a38dbc26b7c5a673959321be6cfa`

## Stages 6–8 still pending

1. Use a single Arty to confirm pin routing, every STATUS and READ phase, post-READ commitment, zero dummy MOSI, actual setup and recovery bounds, preparation margin and behavior with concurrent traffic.
2. Keep the four MISO outputs separate. The present design lacks a demonstrated deselect-controlled output enable. Qualify an approved isolated path and single-board operation before connecting multiple boards.
3. Run reduced-rate sustained traffic and reconcile generated, received, remaining and dropped data, peak levels and timing. No full-rate or sustained performance claim follows from this finite test.
