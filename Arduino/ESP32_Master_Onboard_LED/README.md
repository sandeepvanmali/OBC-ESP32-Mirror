# ESP32 Master · Onboard LED

The DOIT ESP32 DEVKIT V1 has a programmable LED on **GPIO2**. Mode A needs only a USB data cable. The [defaults](./src/config.h) enable the active-high user LED and Mode A address commands. The RGB driver is disabled.

## Demonstrate a transfer

1. Open [ESP32_Master_Onboard_LED.ino](./ESP32_Master_Onboard_LED.ino) in Arduino IDE. Select **DOIT ESP32 DEVKIT V1** with the Espressif **esp32 3.3.12** board package and **Core Debug Level → None**.
2. Click **Verify** to compile. If you intend to replace the current firmware, select the board's USB port, close serial clients and click **Upload**.
3. Open **Tools → Serial Monitor** at **115200 baud**, choose **No line ending** and press **EN**. Watch the programmable LED separately from the power light.
4. In cycle 1 one long flash represents all seven normal selections, including `S2 CH1` at exactly 128 bytes. In cycle 3 the double flash marks residual selections, including `S0 CH1` at 64 bytes with `equal=3`.
5. Send **7** once. When S1 CH3 completes a successful transfer, look for `LED cycle=… S1 CH3 long=2 short=4`. Count two long flashes, a gap and four short flashes.

| LED pattern | Meaning |
|---|---|
| Solid during startup, dark between patterns | Initializing, then idle |
| One 50 ms flash | STATUS polling |
| One 150 ms flash | Normal flush selected |
| Two 90 ms flashes | Residual flush selected |
| Three 40 ms flashes | One or more successful transfers |
| Repeating 125 ms on and 125 ms off | Latched fault. Check the console, correct the cause and reset. |

The LED groups repeated events. Read the cycle totals for exact counts. To select any address, send one hexadecimal digit for `4 × slave + channel`. The two groups encode `slave + 1` and `channel + 1`. Send `-` to cancel a pending request. An empty channel stays silent. The master keeps running while the timer displays the address.

## Other modes

Change `OBC_MODE` in [src/config.h](./src/config.h) and rebuild. `MODE_A` uses generated inputs. `MODE_B` runs manual diagnostics against FPGA ID 0. `MODE_C` captures physical SPI data and `MODE_D` sends a finite generated workload. Address commands automatically turn off in B, C and D. Close Serial Monitor before using the [Python receiver](../../README.md) in C or D.

The [indicator guide](../../docs/onboard-led.md) records the earlier physical Mode A check for address 7. Other address patterns were checked in software. Physical FPGA integration is pending. Review [MISO isolation](../../docs/wiring.md) before connecting FPGA boards.
