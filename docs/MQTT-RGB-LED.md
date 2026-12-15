# MQTT RGB LED Applet

The MQTT RGB LED applet listens for color payloads and sets 8-bit PWM brightness on the red, green, and blue outputs. It does not connect to a broker or subscribe to a topic itself. Connect and subscribe through the AT interface; the applet handles messages received on subscribed topics.

## Select and build

In idf.py menuconfig, choose **tactileOS → Startup applet → MQTT RGB LED**, then build and flash. The applet uses GPIO27 for red, GPIO26 for green, and GPIO25 for blue. PWM runs at 5 kHz with 8-bit duty resolution.

## Connect and subscribe

Connect to a broker and subscribe to the topic that will carry colors. See [[Networking]] for connection and TLS details. For example:

    AT+MQTTCONNECT=mqtts://username:password@broker.example:8883
    AT+MQTTSUB=device/color,0

## Send a color

Publish a payload in the exact format color: #RRGGBB, with six hexadecimal digits. For example:

    AT+MQTTPUB=device/color,color: #43ff22

Hex digits may be uppercase or lowercase. Malformed or fragmented payloads are ignored. The applet accepts messages on any topic the MQTT client has subscribed to. Re-subscribe after reconnecting.

## Wiring the RGB LED

The firmware outputs 3.3 V PWM on GPIO27/26/25. If the RGB board expects a 5 V supply, use the board's 5 V supply and a suitable MOSFET switching stage between the ESP32 GPIO signals and the RGB channels; do not connect 5 V directly to an ESP32 GPIO. For a common-anode board, this is typically one N-channel MOSFET per color channel as a low-side switch. Connect the 5 V supply ground and ESP32 ground together. Follow the board's polarity and wiring diagram, and retain its per-channel current-limiting resistors. A resistor marked 102 is typically 1 kΩ; the board's resistors still affect brightness even when powered at 5 V.

The applet drives channels with direct (non-inverted) PWM duty. Verify whether the board's channel inputs are active-high or active-low; active-low boards may need an inverting transistor arrangement or firmware adjustment.
