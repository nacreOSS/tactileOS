# Numpad Applet

The Numpad applet scans a 4×4 switch matrix and sends key presses as a BLE HID keyboard named **tactileOS Numpad**. The bottom-left switch toggles symbol mode; GPIO2 indicates the mode with the LED.

## Select and pair

1. Choose **tactileOS → Startup applet → Numpad** in menuconfig.
2. Build and flash.
3. Pair with `tactileOS Numpad`.
4. Press a matrix switch after the host has authenticated.

## Wiring

The default pin map fits the right-side header of a 30-pin ESP32 DevKit V1:

| Matrix role | ESP32 pins |
| --- | --- |
| Rows | GPIO23, GPIO22, GPIO21, GPIO19 |
| Columns | GPIO18, GPIO17, GPIO16, GPIO13 |
| Mode LED | GPIO2 |

Connect each switch between one row and one column. Rows are driven one at a time; column inputs use internal pull-downs, so no external pull-down resistors are required. Confirm your board's pin labels: GPIO17/16 may be marked TX2/RX2, and GPIO13 may be marked D13. Do not connect these matrix signals to another active peripheral while using the applet.

## Normal mode

| Row GPIO | GPIO18 | GPIO17 / TX2 | GPIO16 / RX2 | GPIO13 / D13 |
| --- | --- | --- | --- | --- |
| GPIO23 | `1` | `2` | `3` | `+` |
| GPIO22 | `4` | `5` | `6` | `-` |
| GPIO21 | `7` | `8` | `9` | `*` |
| GPIO19 | Symbol toggle | `0` | `=` | `/` |

## Symbol mode

| Row GPIO | GPIO18 | GPIO17 / TX2 | GPIO16 / RX2 | GPIO13 / D13 |
| --- | --- | --- | --- | --- |
| GPIO23 | `!` | `@` | `#` | `_` |
| GPIO22 | `$` | `%` | `^` | `~` |
| GPIO21 | `&` | `*` | `(` | `{` |
| GPIO19 | Symbol toggle | `)` | `|` | `}` |

The scanner runs every 10 ms and requires three consecutive samples to confirm a press or release. This debounce avoids sending multiple key events for switch bounce. The symbol toggle switches the key mapping and turns the GPIO2 LED on in symbol mode.

## Troubleshooting

- Check row/column wiring: each switch must connect one row to one column.
- Verify that the host is paired with `tactileOS Numpad` and authenticated.
- Make sure GPIO17/16 labels have not been swapped for TX2/RX2.
- If a key repeats unexpectedly, inspect for shorts between row and column wires.
- GPIO2 may be shared with an onboard LED; this applet uses it as a mode indicator.
