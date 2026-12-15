# AT Commands

## Connection and syntax

The AT interface is on UART0 at 115200 baud, 8-N-1. End commands with CR, LF, or CRLF. The receiver accepts lines up to 127 characters; longer lines are discarded and return `COMMAND_LINE_TOO_LONG`.

Command names are case-insensitive. Arguments preserve their original case, which matters for Wi-Fi SSIDs, URLs, MQTT URIs, topics, and payloads. Commands with arguments use `=`. Query commands use a trailing `?`.

When echo is enabled, the firmware echoes the command name and `=` but never the argument string. This prevents parameters such as Wi-Fi passwords or broker credentials from being echoed.

## Echo control

| Command | Effect |
| --- | --- |
| `AT+ECHO?` | Report echo state as `+ECHO:1` or `+ECHO:0`. |
| `AT+ECHO=1` | Enable command echo. |
| `AT+ECHO=0` | Disable command echo. |

Echo is enabled by default until a preference is saved. `AT+ECHO=0/1` stores the setting in NVS, so it persists across reboots. The `AT+ECHO=0/1` command itself follows the current echo setting; setting echo off produces no command echo, and setting it back on while off also produces no command echo. If NVS cannot save the change, the command returns `ECHO_SAVE_FAILED` and keeps the previous runtime setting.

## Response format

- Successful commands usually finish with `OK`.
- Failures return `+ERROR: <kind>` followed by `ERROR`.
- Wi-Fi and MQTT state transitions are unsolicited `+WIFI:` or `+MQTT:` lines.
- HTTP response body data is streamed to UART, then followed by `+HTTPSTATUS:<code>` and `OK`.

An unsolicited event may arrive between commands or while a command is running. HTTP GET and the first TLS time synchronization are synchronous, so the UART command loop cannot process another command until they finish.

## Core commands

| Command | Description |
| --- | --- |
| `AT` | Check that the AT interface responds. |
| `AT+GMR` | Print firmware, chip, memory, reset, and runtime information. |
| `AT+RST` | Return `OK`, then restart the device. |
| `AT+GPIO=<pin>,<value>` | Set a supported output to `0` or `1`. |

GPIO writes are limited to GPIOs configured by the firmware: `2, 4, 13, 14, 16, 17, 18, 19, 21, 22, 23, 25, 26, 27, 32, 33`. A selected applet may also use one of these pins, so avoid changing pins owned by the active applet.

## Wi-Fi commands

| Command | Description |
| --- | --- |
| `AT+CWJAP=<ssid>,<password>` | Save the single credential pair in NVS and start a station connection. |
| `AT+CWJAP` | Reconnect with the saved pair. |
| `AT+CWRECONN` | Alias for reconnecting with the saved pair. |
| `AT+CWJAP?` | Report configured SSID, ESP32 station MAC, and connected/disconnected state. It does not report the password. |

The command returns when the request to connect starts, not when the access point has assigned an IP address. Watch for `+WIFI:ASSOCIATED` followed by `+WIFI:CONNECTED,<ip>`. A disconnect produces `+WIFI:DISCONNECTED,REASON:<number>`.

Only one credential pair is stored. New credentials replace the old pair before the connection attempt is made. The input is split at the first comma, so an SSID containing a comma is not representable with this syntax. The password may contain additional commas because the rest of the argument is treated as the password.

## HTTP/S command

| Command | Description |
| --- | --- |
| `AT+HTTPCGET=<url>` | Issue an HTTP GET for an `http://` or `https://` URL. |

For example:

```text
AT+HTTPCGET=http://httpbin.org/get
AT+HTTPCGET=https://example.com/
```

HTTPS validates the server certificate using the ESP-IDF certificate bundle. If the system clock is not already valid, the TLS request first tries to synchronize it with SNTP. The maximum URL length is 119 characters. HTTP response bytes are rendered as text; non-printable bytes other than CR, LF, and tab are replaced with `?`.

## MQTT commands

| Command | Description |
| --- | --- |
| `AT+MQTTCONNECT=<uri>` | Start one MQTT client using an `mqtt://` or `mqtts://` URI. User information may be embedded as `mqtt[s]://user:password@host`. |
| `AT+MQTT?` | Report `STOPPED`, `CONNECTING`, or `CONNECTED`. |
| `AT+MQTTPUB=<topic>,<payload>` | Publish a text payload with QoS 0 and retain disabled. The payload may contain commas. |
| `AT+MQTTSUB=<topic>[,<qos>]` | Subscribe with QoS 0 by default, or QoS 0, 1, or 2 when specified. |
| `AT+MQTTUNSUB=<topic>` | Unsubscribe from a topic. |
| `AT+MQTTDISCONNECT` | Stop and destroy the MQTT client. |

TLS is enabled by `mqtts://` and verifies the broker certificate. The first TLS connection may wait up to 15 seconds for SNTP time synchronization. The client reports connection, errors, subscribe acknowledgements, and incoming data using unsolicited `+MQTT:` lines. Incoming text is quoted and escaped for UART output. Large MQTT payloads may be split across multiple data events; the message ID and offset/total fields identify fragments.

## Startup-applet commands

Only the command set for the selected startup applet is registered.

| Applet | Commands |
| --- | --- |
| Hello Keyboard | `AT+TYPE=<delay_ms>[,<text>]` |
| Joystick Mouse | `AT+MOUSE=0/1`, `AT+MOUSE?`, `AT+MOUSELOG=0/1`, `AT+MOUSELOG?` |
| LED Blinker | `AT+LED=0/1`, `AT+LED?`, `AT+LEDDELAY=<millis>`, `AT+LEDDELAY?` |
| Numpad | No applet-specific AT command. |

See each applet's page for behavior, constraints, and hardware setup: [[Hello Keyboard]], [[Joystick Mouse]], [[LED Blinker]], and [[Numpad]].
