# LED Blinker Applet

The LED Blinker controls an LED connected to GPIO2. Many ESP32 development boards connect GPIO2 to an onboard LED; check the board schematic before attaching an external LED. Use a current-limiting resistor for an external LED.

## Select and build

Choose **tactileOS → Startup applet → LED blinker** in menuconfig, then build and flash the firmware.

## AT controls

```text
AT+LED=1          enable the LED
AT+LED=0          disable the LED
AT+LED?           query enabled state
AT+LEDDELAY=500   set a 500 ms interval
AT+LEDDELAY?      query interval in milliseconds
```

The interval defaults to zero. With blinking enabled and an interval of zero, the LED is held on. With a non-zero interval, the task toggles the output after each interval. Disabling the LED turns it off.

The delay must be a decimal integer that fits in 32 bits. The command wakes the LED task so it applies changed settings promptly. It does not persist across reboot.

## Troubleshooting

- If `AT+LED` succeeds but the board LED does not change, verify that the board's LED is actually connected to GPIO2 and check its active polarity.
- If GPIO2 is also wired to another device, disconnect that device or choose another pin in the source before using the applet.
