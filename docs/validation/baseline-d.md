# Mode D · Physical USB-UART verification

**PASS · 16 December 2026 · 19:34:37 IST**
ESP32 mirror `b59f7dd` · CP2102 · `/dev/cu.usbserial-0001` · 115200 baud, 8N1

The installed firmware generated the 16 logical FPGA inputs inside the ESP32. Its production FIFO and UART worker sent the records through USB to the Mac. The physical FPGA SPI path remains untested.

| Test | Measured result |
|---|---|
| Payload comparison | All 148,246 bytes matched |
| Receiver files | 16 of 16 verified |
| Transfer log | 17 ordered records, all headers, lengths, offsets, file totals and timestamps verified |
| Binary stream | 148,297 bytes including 51 header bytes |
| Device | 17 records, 148,246 bytes, fault code 0 |
| FIFO | Peak 71,337 of 73,728 bytes, 2 space waits |
| Heap | 246,900 bytes free at report, 225,300 minimum |
| UART worker | Minimum unused stack of 3,584 bytes |

## Channel files

File names use one-based IDs. Wire addresses start at zero.

| File | Bytes | First eight bytes in hex, where available |
|---|---:|---|
| `S1_CH1.bin` | 1 | `00` |
| `S1_CH2.bin` | 63 | `11 10 13 12 15 14 17 16` |
| `S1_CH3.bin` | 127 | `22 23 20 21 26 27 24 25` |
| `S1_CH4.bin` | 128 | `33 32 31 30 37 36 35 34` |
| `S2_CH1.bin` | 255 | `3D 3C 3F 3E 39 38 3B 3A` |
| `S2_CH2.bin` | 256 | `4E 4F 4C 4D 4A 4B 48 49` |
| `S2_CH3.bin` | 528 | `5F 5E 5D 5C 5B 5A 59 58` |
| `S2_CH4.bin` | 10,240 | `70 71 72 73 74 75 76 77` |
| `S3_CH1.bin` | 65,535 | `7A 7B 78 79 7E 7F 7C 7D` |
| `S3_CH2.bin` | 65,536 | `8B 8A 89 88 8F 8E 8D 8C` |
| `S3_CH3.bin` | 129 | `9C 9D 9E 9F 98 99 9A 9B` |
| `S3_CH4.bin` | 257 | `AD AC AF AE A9 A8 AB AA` |
| `S4_CH1.bin` | 1,024 | `B7 B6 B5 B4 B3 B2 B1 B0` |
| `S4_CH2.bin` | 7 | `C8 C9 CA CB CC CD CE` |
| `S4_CH3.bin` | 4,096 | `D9 D8 DB DA DD DC DF DE` |
| `S4_CH4.bin` | 64 | `EA EB E8 E9 EE EF EC ED` |

## The 65,536-byte boundary

Log record 7 wrote 65,535 bytes into `S3_CH2.bin`. Record 17 wrote one more at offset 65,535. The 16-bit length field never overflowed. The final byte matched the deterministic pattern.

## Device output

```text
OBC DONE D records=17 payload=148246 heap=246900 min_heap=225300 peak=71337 waits=2 stack=3584 fault=0
```

The reconstructed compact record stream matched the desktop reference byte for byte. Its offline SHA-256 was `ca97f5fdfebfb746629166e1a1eb82535963c8a5232ffa3733e7e160cb81c3c8`. The hash is outside the wire protocol. These tests cannot guarantee arbitrary error detection or exactly-once delivery.

The [CSV](baseline-d.csv), [device summary](baseline-d-stats.txt) and [file hashes](baseline-d-sha256.txt) document capture `20261216_193437`. The binary originals are retained in the separate bench archive. Text files here use LF line endings.
