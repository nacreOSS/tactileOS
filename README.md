<h1 align="center"> 
tactileOS
</h1>
<p align="center">
An OS for the ESP32. Very early stages. 
</p>

`tactileOS` is ESP-IDF firmware for the ESP32-WROOM. Its core provides the UART
AT interface, shared Bluetooth services, and an applet startup point. Applets
add device behavior and can register their own AT commands.

## Architecture

```text
main.c
 ├─ at.c          UART command parser and built-in commands
 ├─ bluetooth.c   shared Bluedroid, security, advertising, and link state
 └─ applets.c     starts the selected applet
      ├─ hello_keyboard.c  BLE keyboard and AT+TYPE
      ├─ joystick_mouse.c BLE mouse and AT+MOUSE / AT+MOUSELOG
      └─ led_blinker.c    GPIO2 LED and AT+LED / AT+LEDDELAY
```

An applet implements the `tactile_applet_t` start interface. At startup,
`applets.c` starts the applet selected in menuconfig. Each applet can use the
Bluetooth API and register AT extensions through `at_register_command()`;
the AT parser dispatches those commands and provides shared `OK` and error
responses. Only one applet is selected because the examples each own the BLE
HID profile.

## Build

With ESP-IDF 6.1 installed and exported:

```sh
idf.py set-target esp32
idf.py menuconfig  # tactileOS → Startup applet
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

## Example applets

- **Hello keyboard:** Pair with `tactileOS Keyboard`, then send
  `AT+TYPE=5000[,text]` over UART0 to type after a delay.
- **Joystick mouse:** Uses GPIO34 and GPIO35 for joystick axes and GPIO39 for
  an optional active-low switch. GPIO39 requires an external pull-up. The
  `AT+MOUSE` command enables or pauses reports; `AT+MOUSELOG` toggles `(x, y)`
  position output. Mouse movement has a deadzone to limit drift.
- **LED blinker:** Select it under `tactileOS` → Startup applet. `AT+LED=1`
  enables the LED and `AT+LED=0` turns it off. `AT+LEDDELAY=<millis>` sets
  the toggle interval while enabled; zero holds it on.
