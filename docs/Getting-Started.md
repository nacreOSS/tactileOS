# Getting Started

This guide builds and flashes tactileOS to an ESP32. The project currently documents ESP-IDF 6.1.

## Requirements

- ESP-IDF 6.1 installed and exported in the shell.
- An ESP32 development board with a USB-to-UART bridge.
- A USB cable that supports data.
- A serial terminal such as `idf.py monitor`, `screen`, or `picocom`.

The MQTT client is an ESP-IDF managed component declared in `main/idf_component.yml`. The first configure/build may need network access so ESP-IDF Component Manager can resolve `espressif/mqtt`.

## Configure and build

From the repository root:

```sh
idf.py set-target esp32
idf.py menuconfig
idf.py build
```

In menuconfig, select the startup applet under **tactileOS → Startup applet**. The default is Hello Keyboard. Menuconfig stores the choice in `sdkconfig`; `sdkconfig.defaults` supplies project defaults.

## Flash and open the monitor

```sh
idf.py -p /dev/ttyUSB0 flash monitor
```

Replace `/dev/ttyUSB0` with the serial device for your board. If you prefer separate steps:

```sh
idf.py -p /dev/ttyUSB0 flash
idf.py -p /dev/ttyUSB0 monitor
```

To leave `idf.py monitor`, press `Ctrl+]`.

## UART settings

The AT interface uses UART0 at **115200 baud, 8 data bits, no parity, 1 stop bit**. Firmware configures GPIO1 as TX and GPIO3 as RX. On most development boards, connecting USB also connects this UART through the onboard bridge.

Send one command followed by carriage return (`CR`), line feed (`LF`), or `CRLF`. Echo defaults to enabled on first boot; the `AT+ECHO=0/1` preference is saved to NVS and survives reboot. Arguments after `=` are intentionally not echoed. See [[AT Commands]].

## First checks

1. Send `AT`; expect `OK`.
2. Send `AT+GMR`; expect module and firmware information, ending in `OK`.
3. Check that the selected applet started in the boot logs. The active applet depends on the menuconfig choice.
4. If using a BLE applet, pair with its advertised name and follow that applet's guide.

## Clean rebuilds

If switching IDF targets or diagnosing a stale configuration, run:

```sh
idf.py fullclean
idf.py set-target esp32
idf.py menuconfig
idf.py build
```

`fullclean` removes generated build output; it does not remove source files. It may require reconfiguration and component resolution on the next build.
