# ESP32 Master · RGB LED matrix

This version uses the ESP32 RMT peripheral on **GPIO33** to drive 16 WS2812B pixels. The [defaults](./src/config.h) enable the matrix, disable the onboard LED and select Mode A with live snapshots. **Physical matrix and FPGA validation are pending.**

## Set up the display

1. With power disconnected, follow the [wiring instructions and pin table](../../docs/led-display.md). Use a separate regulated 5 V supply for the matrix and buffer, a shared ground, and a 3.3 V to 5 V logic buffer between GPIO33 and **DIN**. Keep external +5 V separate from the ESP32's USB supply.
2. Face the panel with pixel 0 at top left. Rows represent slave IDs 0–3 and columns represent channel IDs 0–3. The default index is `4 × slave + channel`. Set `OBC_LED_SERPENTINE` to `1` if the second and fourth rows run right to left.
3. Open [ESP32_Master_RGB_LED.ino](./ESP32_Master_RGB_LED.ino) in Arduino IDE. Select **DOIT ESP32 DEVKIT V1** with Espressif **esp32 3.3.12** and **Core Debug Level → None**. Click **Verify**. To install the build, confirm the wiring, power the matrix and buffer, connect USB, select the port, close serial clients and click **Upload**. This replaces the installed firmware.
4. Open **Tools → Serial Monitor** at **115200 baud** and press **EN**. Mode A generates all 16 inputs on the ESP32. If startup reports `LED display unavailable`, the master continues without the display.

## Read the colours

| Colour | Event |
|---|---|
| Off | Empty or idle |
| Blue | STATUS request |
| Yellow | 1–127 bytes waiting |
| Steady green | Normal flush selected |
| Purple | Residual flush selected |
| Cyan | READ started after FIFO reservation |
| Two green pulses | Successful local transfer |
| Red until reset | Failure |

Live snapshots can miss brief states. To step through the event order, set `OBC_LED_DEMO` to `1` in [src/config.h](./src/config.h) and rebuild in Mode A. Follow **S2 CH1** at 128 bytes in cycle 1 and **S0 CH1** at 64 bytes on its third equal observation in cycle 3. The paced display can trail Serial Monitor and skip later cycles when the queue fills. Scheduling continues at its original rate.

Brightness defaults to `OBC_LED_BRIGHTNESS=32`, refresh to `OBC_LED_HZ=50` and event duration to `OBC_LED_EVENT_MS=160`. See the [display guide](../../docs/led-display.md) for limits.

## Other modes

Return `OBC_LED_DEMO` to `0` before changing `OBC_MODE` and rebuilding. `MODE_B` issues manual diagnostics to FPGA ID 0. `MODE_C` captures physical SPI data. `MODE_D` exercises the USB-UART receiver with a finite generated workload. Check [MISO isolation](../../docs/wiring.md) before wiring FPGA hardware. For C or D, close Serial Monitor and use the [Python receiver](../../README.md).
