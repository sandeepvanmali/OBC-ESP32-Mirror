# ESP32 Master · Without LED

Use this sketch to watch the scheduler in Serial Monitor or measure capture performance with both indicators disabled. The default [configuration](./src/config.h) sets `OBC_MODE` to `MODE_A` and both `OBC_ONBOARD_LED` and `OBC_LEDS` to `0`. The board's power and USB activity lights may still be visible.

## Run the scheduling demonstration

1. Keep this folder intact and open [ESP32_Master_Without_LED.ino](./ESP32_Master_Without_LED.ino) in Arduino IDE. Select **DOIT ESP32 DEVKIT V1** with the Espressif **esp32 3.3.12** board package and **Core Debug Level → None**.
2. Click **Verify** to compile. For installation, connect the board by USB, select its port, close any serial clients and click **Upload**. Upload replaces the installed firmware.
3. Open **Tools → Serial Monitor** at **115200 baud** and press **EN**. Mode A generates inputs for all 16 addresses on the ESP32. It requires no FPGA.
4. Find `S2 CH1 occupancy=128 equal=0 READ=128 NORMAL` in cycle 1. The threshold includes exactly 128 bytes. Then follow `S0 CH1` at 64 bytes. Its third equal observation in cycle 3 triggers `READ=64 RESIDUAL`.
5. Compare the `requested` total with the completed `bytes` in each cycle. The five-cycle reference has **39 successes, zero failures and 11,335 payload bytes**. Check `pattern=PASS` in each summary.

## Select another mode

Change the default `#define OBC_MODE MODE_A` in [src/config.h](./src/config.h) and rebuild. Leave the four numeric mode definitions intact.

| Value | Input and output |
|---|---|
| `MODE_A` | Generated inputs, text trace and local byte checks. |
| `MODE_B` | One physical FPGA at ID 0. Send `s` for STATUS or `i` for the wrong-ID test. Keys `0`–`3` consume the selected channel and verify its known test pattern. |
| `MODE_C` | Physical SPI collection, one FPGA by default, with binary USB-UART capture. |
| `MODE_D` | Finite generated workload for the 16-channel USB-UART receiver check. |

For C or D, close Serial Monitor and follow the [Python receiver instructions](../../README.md). Only one program can own the port. Physical FPGA integration remains unverified. Read the [wiring and MISO isolation requirements](../../docs/wiring.md) before connecting FPGA hardware.
