# Source audit and migration decisions

## Pinned references

| Role | Revision checked |
|---|---|
| [Arduino GIGA master](https://github.com/sandeepvanmali/OBC-Master-Controller/tree/181d4f8f5487e9376cda4b45fe34369b121f8060) | `181d4f8f5487e9376cda4b45fe34369b121f8060`, baseline for the port. |
| [Arty slave](https://github.com/VISHALN1509/major_slave/tree/9c58441161685ca151bf2cdaca14465ab2193fea) | `9c58441161685ca151bf2cdaca14465ab2193fea`, inspected checkout. |

GIGA paths below are under [Arduino/GIGA_SPI_MASTER_TEST](https://github.com/sandeepvanmali/OBC-Master-Controller/tree/181d4f8f5487e9376cda4b45fe34369b121f8060/Arduino/GIGA_SPI_MASTER_TEST). Slave paths are under [slave_coding/SLAVE_Application](https://github.com/VISHALN1509/major_slave/tree/9c58441161685ca151bf2cdaca14465ab2193fea/slave_coding/SLAVE_Application) unless stated otherwise. The audit covered the application, its protocol, hardware and timing documents, native tests, generated platform BSP, Vivado design, XSA and implementation reports. No slave changes are needed for the packet layout.

The [ESP32 implementation](../Arduino/ESP32_Master_Without_LED/src/) is shared in source form by all three sketches. The [cross-protocol test](../tests/cross_protocol.cpp) links each codec with the pinned slave C sources on a desktop. It does not qualify the physical SPI bus.

## Compatibility matrix

| Concern | GIGA reference | Arty implementation | Mirror decision or unresolved test |
|---|---|---|---|
| Packed byte | `protocol.cpp` encodes slave 7–6, channel 5–4, operation 3–2, flags 1–0 | `src/spi_protocol.h,c` decode the same fields. Only zero flags accepted. Reply uses locked ID and requested channel. | Preserve GIGA codec. Require exact header including flags, tightening GIGA's receive check. |
| Commands and ACK | STATUS, READ, WRITE, CONTROL are 0,1,2,3. ACK OK, ERROR, BUSY, INVALID are 0,1,2,3. | Nonzero unavailable READ gives ERROR. Wrong ID, bad flags, zero length, unsupported opcode or bad request size gives INVALID. BUSY is defined but unused. | Issue only STATUS and READ. Reject every non-OK reply except the explicit negative probe. |
| STATUS | `spi_transaction.cpp` sends 1, receives 3 bytes | `prepare_reply` reports min(used,65535) big endian, no reservation | Poll all active channels. Up to three attempts. A zero return at S0 CH0 alone could be a disconnected line. Test nonzero headers. |
| READ | 3-byte request, 3-byte response header then exact N | `channel_buffer.c` and `spi_protocol.c` reserve 1–65535 available bytes. `channel_peek` starts at tail. | Pre-reserve N+3 in RAM. Preserve packed FPGA byte, exact big-endian length and order. Leave CS asserted across the header, payload and ring wrap. |
| Full channel | 64 KiB physical capacity, uint16 wire fields | Unsigned head minus tail can reach 65536. Full channel drops new arrivals. | Read 65535. With no arrivals, poll the remaining byte three times before scheduling it. Never encode 65536 as zero. |
| SPI format | `spi_bus.cpp` uses MSB first, mode 0, zero-filled response MOSI | `src/platform_hw.c` selects XSpi options 0. BSP selects standard 8-bit slave, default MSB, CPOL/CPHA clear. `spi4_fsm.c` faults on nonzero response MOSI. | Start at 1 MHz. Arduino-ESP32 3.3.12 `esp32-hal-spi.c::spiTransferBytesNL` sends FF for null TX. Use aligned zero-filled 64-byte blocks and exact clock lengths. |
| CS timing | Two separate transactions, 50 µs between request and response. No guaranteed setup or recovery interval. | `src/spi4_fsm.c` polls latched assertion and current status. Needs active CS and empty RX on first observation. Ends only when deselected and RX drained, checking late faults. | Add 50 µs low setup per phase and 50 µs high after each phase, including errors. Request gap is max(high, preparation). Qualify both under load. |
| Service and abort | GIGA assumes valid reply signals success | SPI4 starts with one zero filler. It preloads and refills TX and drains RX in visits of up to 32 entries per direction from 256-entry FIFOs. A clean witnessed response requires queued = received = 3+N. A fault releases the reservation, resets SPI4 and checks restoration. | Preserve pauses within a single assertion. After ambiguous READ, latch error and stop. No automatic replay. Check post-READ occupancy in B. A good header cannot establish commitment. |
| Concurrent ingress | Scheduling belongs to master | `src/main.c` interleaves SPI4 with service of four channels. `platform_hw.c` polls SPI0–3 and UART0–3, drains inactive sources, appends selected bytes and counts errors. Input remains subject to overflow while data is reserved. | Match source rates to the serial budget. Compare ingress, committed, queued, received, remaining and drop counters. |
| ID and platform | Four independent active-low CS lines | GPIO0 locks button code 0–3 at boot after stable samples. Switch bits select SPI or UART. UART4 is debug. 100 MHz MicroBlaze, data BRAM 0xC0000000–0xC003FFFF, each channel spaced by 0x10000. SPI4 base 0x44A40000. | Default to ID 0. Check the actual console for Ready. Use GPIO25/26/27/32 in address order only after isolation. |
| MISO | Shared return assumes deselected devices release it | SPI4 `io1_o` connects directly to MISO_4. `io1_t` is unconnected. Placed output is not a tri-state buffer. | **Direct multi-board connection is blocked.** See [evidence and isolation procedure](wiring.md). Any FPGA or hardware modification needs separate approval. |
| Scheduling | `master_fsm.cpp`, `scheduler.cpp` and `simulation.cpp` | No slave scheduling or automatic flush | Retain IDLE → POLL_STATUS → EVALUATE → TRANSFER → CYCLE_COMPLETE → IDLE. Poll slave-major, channel-minor. Read every selection in that order before repolling. ERROR latches. |
| Simulation | Initial levels, arrival matrices and per-channel XOR pattern in `simulation.cpp` | No physical dependency | A uses original arrivals, one-second display pacing. D seeds a finite workload in all channels. Both call the same master logic and publish into the production ring. |
| Host delivery | `host_protocol.h` compact 3+N record, `host_manager.cpp` Ethernet batching | No host commit message | UART sends the identical compact record. Session controls are outside records. No Ethernet, CRC, sequence, padding, resend or new FPGA transaction. |

For a worked example, slave 1 channel 3, 528 bytes, STATUS sends `70` and receives `70 02 10`. READ sends `74 02 10` and receives `70 02 10` followed by 528 bytes. The receiver saves those bytes to `S2_CH4.bin`.

### Scheduling and limits

The first nonempty observation below 128 counts as one. A change starts again at one. Empty or invalid STATUS and completed reads clear the history. The third equal observation selects the entire residual. Larger occupancies are selected immediately, with the complete snapshot length. There is no physical polling period or per-channel quota. A failing poll prevents a partial snapshot from initiating destructive transfers. Any READ fault stops the pass. Host STOP ends collection at an FSM transition, after any active transfer pass.

The [slave timing contract](https://github.com/VISHALN1509/major_slave/blob/9c58441161685ca151bf2cdaca14465ab2193fea/slave_coding/SLAVE_Application/MASTER_TIMING_CONTRACT.md) explains why 50 µs turnaround cannot by itself ensure a witnessed start. A missed edge can yield a plausible reply while the FPGA retains bytes. Downstream loss is also possible after a clean slave commit. Deterministic comparison tests known data. The format cannot detect arbitrary payload corruption, guarantee exactly-once delivery or resynchronize reliably after lost bytes.

## Memory and synchronization

The GIGA's 131072-byte ring in `master_buffer.cpp`, shared 65535-byte scratch in `simulation.cpp` and 65538-byte host staging area in `host_manager.cpp` total **262145 bytes**, before the 1024-byte SPI scratch, 8192-byte Ethernet thread and other state. The original host removes data into staging before network writes. Its 10 ms capacity wait is unsuitable for this UART.

The mirror allocates **73728 bytes** once and checks allocation. One record can occupy 65538 bytes, leaving 8190. The producer reserves free space, fills at most two spans across wrap and publishes only a complete record. The consumer retains the entire oldest record across short writes, advancing its private offset until the driver accepts every byte. A single atomic occupancy counter uses acquire loads and acquire-release updates. Head and reservation are producer-only, tail and UART offset consumer-only. No critical section spans SPI, backpressure waits or serial I/O. Peaks are sampled by the producer at publication.

The existing Arduino loop owns the FSM. Only C and D add a 4096-byte priority-1 FreeRTOS worker on core 0, leaving the normal Arduino loop on core 1. It needs no payload array, yields one tick when empty or blocked and can drain UART while SPI runs. Its minimum unused stack is included in the final report. A and B consume synchronously for comparison. UART0 uses the default zero software TX ring and the signed return from [uart_tx_chars](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/peripherals/uart.html). Arduino-ESP32 3.3.12 `HardwareSerial.cpp::write` returns the requested size even when the HAL cannot confirm it. Driver acceptance cannot prove storage on the PC.

115200 baud at 8N1 gives 11520 wire bytes/s. A maximum record needs 5.689 s ideally. The complete FIFO takes 6.4 s. Both space and zero-progress timeouts are twice the whole FIFO time plus one second, **13800 ms**. The 128-byte write offer limits each visit to UART hardware. It never limits SPI READ size.

Original design targets are 20 MHz SPI, 90% utilization, 2.25 MB/s effective, 128000 B/s per channel, 512000 B/s per FPGA and 2.048 MB/s aggregate. These are design specifications. The mirror uses 1 MHz SPI and a much slower serial host path for functional tests.
