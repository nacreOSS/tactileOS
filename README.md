# tactileOS

tactileOS is an ESP-IDF firmware for the ESP32-WROOM module. The command
interface and applets are written in C and run under ESP-IDF's FreeRTOS runtime.
The Bluetooth runtime is part of tactileOS and uses Bluedroid; applets use its
advertising, connection, and authentication APIs. The `hello_keyboard` applet
uses Espressif's `esp_hid` component to provide a BLE keyboard example.

## Build and flash

Install ESP-IDF 6.1 with the ESP32 toolchain, then source its `export.sh`:

```sh
. "$HOME/esp/esp-idf/export.sh"
idf.py set-target esp32
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

Replace `/dev/ttyUSB0` with the serial port for the board. The build uses the
4 MB flash layout selected in `sdkconfig.defaults`.

## Serial commands

UART0 uses 115200 baud, 8 data bits, no parity, and one stop bit. Its pins are
GPIO1 (TX) and GPIO3 (RX).

- `AT` replies `OK`.
- `AT+GMR` reports chip, firmware, MAC, and flash information.
- `AT+RST` or `AT-RST` reboots the module.
- `AT+GPIO=<pin>,<0|1>` sets an allowed output pin.
- `AT+TYPE=<wait_ms>[,<text>]` types text over BLE after the delay. If omitted,
  the text defaults to `Hello World`.

Commands are case insensitive. GPIO output is restricted to GPIO 2, 4, 13, 14,
16-19, 21-23, 25-27, and 32-33 to avoid WROOM flash, UART, input-only, and
other reserved pins.

## BLE keyboard applet

The device advertises as `tactileOS Keyboard`. Pair and connect from a host,
then send `AT+TYPE=5000` to type `Hello World` after five seconds. To override
the text, send for example `AT+TYPE=1000,Hello from tactileOS`. Supported text
uses standard US keyboard characters (letters, digits, punctuation, and spaces).
Disconnecting makes the device advertise again.

## Firmware layout and applets

- `main/bluetooth.c` owns Bluetooth controller and Bluedroid startup, pairing
  security, advertising, and connection state.
- `main/at.c` implements built-in AT commands and the extension command registry.
- `main/applets.c` starts the applets included in the firmware.
- `main/applets/hello_keyboard.c` is an example applet. It creates the HID
  keyboard and registers `AT+TYPE` through `at_register_command()`.

An applet implements a `tactile_applet_t` descriptor with a start function and
adds that descriptor to the registry in `main/applets.c`. Applets can register
commands by name; the AT handler receives the original text after `=` and can
reply with `at_respond_ok()` or `at_respond_error()`.

Choose the startup applet with `idf.py menuconfig`, under `tactileOS` → Startup
applet. Only one applet starts at a time because each example owns the active
BLE HID profile.

### Joystick mouse

Select `Joystick mouse` as the startup applet. Connect joystick X to GPIO34,
joystick Y to GPIO35, and the active-low switch to GPIO39. GPIO39 has no
internal pull-up, so provide an external pull-up to 3.3 V; connect joystick
ground to board ground and power the joystick from 3.3 V. After pairing, the
stick moves the pointer and its switch clicks the left mouse button. `AT+MOUSE=1`
enables reports and `AT+MOUSE=0` pauses them. Position changes are printed as
`(x, y)`; use `AT+MOUSELOG=1` to enable logging or `AT+MOUSELOG=0` to disable it.
Mouse movement has a 450-count ADC deadzone around the 2048 center to reduce
drift.
