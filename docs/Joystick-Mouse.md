# Joystick Mouse Applet

The Joystick Mouse applet advertises a BLE HID mouse named **tactileOS Mouse**. It reads two analog joystick axes and an optional active-low switch.

## Hardware

The applet uses these ESP32 pins:

| Signal | ESP32 connection |
| --- | --- |
| X axis | GPIO34 / ADC1 channel 6 |
| Y axis | GPIO35 / ADC1 channel 7 |
| Optional button | GPIO39, active low |
| Ground | ESP32 GND |
| Joystick supply | Use a supply compatible with the ESP32 ADC input range. |

GPIO34 and GPIO35 are input-only pins, which is suitable for ADC readings. GPIO39 has no internal pull-up in this applet; add an external pull-up if a switch is connected. Wire the switch so a press pulls GPIO39 low.

## Select, pair, and use

1. Select **tactileOS → Startup applet → Joystick mouse** in menuconfig.
2. Build and flash.
3. Pair the host with `tactileOS Mouse`.
4. Move the joystick to generate relative mouse reports.

The applet samples the axes every 20 ms. Values near the calibrated center are suppressed by a deadzone to reduce drift; larger deflections produce movement up to the configured maximum step. The optional switch maps to the left mouse button.

## AT controls

```text
AT+MOUSE=1       enable mouse reports
AT+MOUSE=0       pause mouse reports and release buttons
AT+MOUSE?        query enabled state
AT+MOUSELOG=1    enable `(x, y)` position output
AT+MOUSELOG=0    disable position output
AT+MOUSELOG?     query logging state
```

Both controls default to enabled at boot. Position logs are unsolicited UART output and may interleave with command responses. Mouse movement continues to be sampled while reports are paused, but no HID movement is sent.

## Troubleshooting

- If the cursor drifts while centered, verify that the joystick is powered and grounded correctly; a larger deadzone or per-stick calibration may be needed.
- If one axis moves in the opposite direction, swap the axis wiring or invert that axis in the applet mapping.
- If the optional button behaves inconsistently, check the active-low wiring and external pull-up.
- Pairing must complete before the host receives HID reports.
