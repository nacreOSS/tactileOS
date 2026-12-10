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
 ├─ network/
 │    ├─ wifi.c   station connection and saved credentials
 │    ├─ http.c   HTTP/S client and AT+HTTPCGET
 │    └─ mqtt.c   MQTT client and AT+MQTT commands
 └─ applets.c     starts the selected applet
      ├─ hello_keyboard.c  BLE keyboard and AT+TYPE
      ├─ joystick_mouse.c BLE mouse and AT+MOUSE / AT+MOUSELOG
      ├─ led_blinker.c    GPIO2 LED and AT+LED / AT+LEDDELAY
      └─ numpad.c         BLE keyboard driven by a 4×4 switch matrix
```

An applet implements the `tactile_applet_t` start interface. At startup,
`applets.c` starts the applet selected in menuconfig. Each applet can use the
Bluetooth API and register AT extensions through `at_register_command()`;
the AT parser dispatches those commands and provides shared `OK` and error
responses. Applets can also use `wifi.h` to connect to a Wi-Fi network, check
the link state, and perform HTTP GET requests with a response data callback.
Only one applet is selected because the examples each own the BLE HID profile.

## Build

With ESP-IDF 6.1 installed and exported:

```sh
idf.py set-target esp32
idf.py menuconfig  # tactileOS → Startup applet
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

## Example applets

The AT interface echoes commands by default. `AT+ECHO=0` disables command
echoing and `AT+ECHO=1` enables it; `AT+ECHO?` reports the current setting.
When echo is enabled, commands with `=` echo only through the equals sign, so
their parameter values (including Wi-Fi passwords) are not sent back.

- **Wi-Fi:** `AT+CWJAP=<ssid>,<password>` saves the single credential pair in
  NVS and starts a station connection. Use `AT+CWJAP` or `AT+CWRECONN` later
  (including after reboot) to reconnect with the saved pair. The command
  returns when the connection attempt starts; use `AT+HTTPCGET=<url>` after
  the station has connected. The GET response body is written to UART,
  followed by `+HTTPSTATUS:<code>` and `OK`. `AT+CWJAP?` reports the configured
  SSID, the ESP32 station MAC, and connection state without exposing the
  password.
- **HTTP/S:** `AT+HTTPCGET=<url>` performs a GET over `http://` or `https://`.
  HTTPS validates the server certificate against the ESP-IDF certificate
  bundle and synchronizes the clock with SNTP first when needed.
- **MQTT:** `AT+MQTTCONNECT=<uri>` connects to an `mqtt://` or `mqtts://`
  broker. MQTT over TLS verifies the broker certificate and synchronizes the
  clock first when needed. Then use
  `AT+MQTTSUB=<topic>[,<qos>]`, `AT+MQTTPUB=<topic>,<payload>`,
  `AT+MQTTUNSUB=<topic>`, and `AT+MQTTDISCONNECT`. `AT+MQTT?` reports
  connection state; received messages and connection changes are reported
  unsolicited on UART. Broker credentials can be included in the URI. Applets
  can use the APIs in `network/http.h` and `network/mqtt.h`.

- **Hello keyboard:** Pair with `tactileOS Keyboard`, then send
  `AT+TYPE=5000[,text]` over UART0 to type after a delay.
- **Joystick mouse:** Uses GPIO34 and GPIO35 for joystick axes and GPIO39 for
  an optional active-low switch. GPIO39 requires an external pull-up. The
  `AT+MOUSE=1/0` enables or pauses reports; `AT+MOUSE?` queries that state.
  `AT+MOUSELOG=1/0` toggles `(x, y)` position output, and `AT+MOUSELOG?`
  queries it. Mouse movement has a deadzone to limit drift.
- **LED blinker:** Select it under `tactileOS` → Startup applet. `AT+LED=1`
  enables the LED and `AT+LED=0` turns it off; `AT+LED?` queries its state.
  `AT+LEDDELAY=<millis>` sets the toggle interval while enabled and
  `AT+LEDDELAY?` queries it; zero holds it on.
- **Numpad:** Select it under `tactileOS` → Startup applet and pair with
  `tactileOS Numpad`. On a WROOM-based 30-pin ESP32 DevKit V1, the default
  matrix pins are all on the right-side header: rows GPIO23, GPIO22, GPIO21,
  GPIO19; columns GPIO18, GPIO17 (`TX2`), GPIO16 (`RX2`), GPIO13 (`D13`). The
  board may print `TX2` and `RX2` instead of GPIO17 and GPIO16. Wire switches between
  each row and column; the column inputs use internal pull-downs, so no
  external pull-down resistors are needed. Each key press is sent over BLE
  after pairing.
  The bottom-left key toggles symbol mode and the GPIO2 LED.

  Normal mode:

  | Row GPIO | Column 1 · GPIO18 | Column 2 · GPIO17 / TX2 | Column 3 · GPIO16 / RX2 | Column 4 · GPIO13 / D13 |
  | -------- | ----------------- | ----------------------- | ----------------------- | ----------------------- |
  | GPIO23   | 1                 | 2                       | 3                       | +                       |
  | GPIO22   | 4                 | 5                       | 6                       | -                       |
  | GPIO21   | 7                 | 8                       | 9                       | *                       |
  | GPIO19   | Symbol toggle     | 0                       | =                       | /                       |

  Symbol mode:

  | Row GPIO | Column 1 · GPIO18 | Column 2 · GPIO17 / TX2 | Column 3 · GPIO16 / RX2 | Column 4 · GPIO13 / D13 |
  | -------- | ----------------- | ----------------------- | ----------------------- | ----------------------- |
  | GPIO23   | !                 | @                       | #                       | _                       |
  | GPIO22   | $                 | %                       | ^                       | ~                       |
  | GPIO21   | &                 | *                       | (                       | {                       |
  | GPIO19   | Symbol toggle     | )                       | \|                      | }                       |
