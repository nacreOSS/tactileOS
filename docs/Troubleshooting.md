# Troubleshooting

## Build and flash

### ESP-IDF or dependency error

The project targets ESP-IDF 6.1 and declares `espressif/mqtt` in `main/idf_component.yml`. Export the expected IDF environment and allow Component Manager to resolve the dependency on the first build. If changing targets or recovering a stale configuration, use `idf.py fullclean`, then configure and build again.

### Wrong or busy serial port

Check the device path with your operating system's serial-device listing, close other monitor programs, and confirm the USB cable supports data. Flash/monitor at 115200 baud.

## AT interface

### `UNKNOWN_COMMAND`

Confirm that the command is spelled correctly and that the intended applet/service initialized. Applet-specific commands exist only for the selected startup applet. Network command names are registered during network startup.

### Arguments appear missing or changed

Only command names are case-normalized. Arguments preserve case and are not echoed. Commands with arguments echo only their prefix through `=`, so a terminal may display `AT+CWJAP=` followed by a response without showing the typed SSID/password.

### `COMMAND_LINE_TOO_LONG`

The UART parser accepts at most 127 input characters per command line. Keep URIs, topics, and payloads within that limit.

## Bluetooth and applets

### Peripheral not visible

Confirm the expected BLE applet is selected, rebuild/flash it, and check boot output for HID initialization errors. Each example advertises a specific name: `tactileOS Keyboard`, `tactileOS Mouse`, or `tactileOS Numpad`.

### Pairing succeeds but no HID input arrives

Wait for BLE authentication before sending keyboard input. For the mouse, make sure the reports are enabled with `AT+MOUSE?`. For the numpad, verify matrix wiring and ensure each switch connects one row to one column.

## Wi-Fi

### `AT+CWJAP` reports `UNKNOWN_COMMAND`

Rebuild and flash a firmware version that includes the network module. Check boot logs for Wi-Fi initialization errors.

### Disconnect reason 201

Reason 201 means the station did not find a matching access point during scan. Check SSID spelling, 2.4 GHz range, signal strength, and router security mode. The current driver sets a WPA2 threshold for a non-empty password.

### `AT+HTTP...` or MQTT says Wi-Fi is not connected

Wait for `+WIFI:CONNECTED,<ip>` after `AT+CWJAP`. `OK` from CWJAP only means the request to connect was accepted.

## HTTP/S and MQTT

### HTTPS or MQTT/TLS certificate/time error

TLS verification depends on the system clock. Secure requests try SNTP using `pool.ntp.org` and fail if the clock cannot synchronize within 15 seconds. Confirm internet/DNS access and retry after Wi-Fi has an IP address.

### MQTT connection rejected

Check the broker URI scheme, host, port, username, and password. Use `mqtts://` for TLS. Some brokers limit rapid connection attempts; wait instead of retrying continuously.

### MQTT subscription returns no data

Check the exact topic and whether the broker publishes only future changes. Some feed services require a special `/get` topic to request the latest value. Check that the client emitted `+MQTT:CONNECTED` before subscribing.

### MQTT LED does not change GPIO2

Check that the MQTT LED startup applet is selected, the broker is connected, and `AT+MQTTSUB` subscribed to the topic receiving the command. Publish the exact lowercase payload `ledon` or `ledoff`, without quotes, whitespace, or a newline. This applet ignores other payloads and fragmented MQTT messages.

### Wi-Fi affects BLE timing

Wi-Fi and BLE share the ESP32's 2.4 GHz radio. Both can remain active, but bursts of Wi-Fi traffic may affect BLE latency. Reduce request frequency if a real-time HID applet feels delayed.
