# Applet Examples

tactileOS includes five mutually exclusive startup applets. Choose one under **tactileOS → Startup applet** in menuconfig, then rebuild and flash.

| Applet | BLE peripheral | Hardware | AT extensions |
| --- | --- | --- | --- |
| Hello Keyboard | `tactileOS Keyboard` | None | `AT+TYPE` |
| Joystick Mouse | `tactileOS Mouse` | Two analog axes and optional switch | `AT+MOUSE`, `AT+MOUSELOG` |
| LED Blinker | None | GPIO2 LED | `AT+LED`, `AT+LEDDELAY` |
| Numpad | `tactileOS Numpad` | 4×4 switch matrix and GPIO2 LED | None |
| MQTT LED | None | GPIO2 LED | None |

The applets that implement BLE HID advertise their respective peripheral names. Pair the host with the selected device before sending keyboard text or mouse reports. Applet command handlers are registered only by the selected applet.

## Individual guides

- [[Hello Keyboard]] — delayed BLE keyboard typing over UART.
- [[Joystick Mouse]] — BLE mouse driven by ADC axes and a switch.
- [[LED Blinker]] — GPIO2 state and blink interval control.
- [[Numpad]] — wiring, key layout, symbol mode, and BLE pairing.
- [[MQTT LED]] — control GPIO2 from `ledon` and `ledoff` MQTT messages.

To make another applet, follow [[Creating an Applet]].
