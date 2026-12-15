# MQTT LED Applet

The MQTT LED applet listens to MQTT messages and controls GPIO2. It does not connect to a broker or subscribe to a topic itself. Connect and subscribe through the AT interface; the applet handles the message payloads on the subscribed topic.

## Select and build

In `idf.py menuconfig`, choose **tactileOS → Startup applet → MQTT LED**, then build and flash. This applet uses GPIO2 as an output and sets the LED off at startup. As with the LED Blinker applet, a high output level means on.

## Connect and subscribe

Connect using the broker URI, then wait for `+MQTT:CONNECTED`:

```text
AT+MQTTCONNECT=mqtts://username:password@broker.example:8883
```

Subscribe to the topic where commands will arrive:

```text
AT+MQTTSUB=device/control,0
```

For Adafruit IO, a feed named `control` uses the topic `<username>/feeds/control`:

```text
AT+MQTTCONNECT=mqtts://YOUR_USERNAME:YOUR_AIO_KEY@io.adafruit.com:8883
AT+MQTTSUB=YOUR_USERNAME/feeds/control,0
```

Keep the broker credential private. See [[Networking]] for MQTT URI, TLS, and Adafruit IO details.

## Send LED commands

Publish the exact payload `ledon` to turn GPIO2 on, or `ledoff` to turn it off. The commands are lowercase and must not contain quotes, spaces, or a newline. For example, using the AT publisher:

```text
AT+MQTTPUB=device/control,ledon
AT+MQTTPUB=device/control,ledoff
```

The applet writes an unsolicited status line after handling a command:

```text
+MQTTLED:ON
+MQTTLED:OFF
```

Other payloads are ignored. Commands must arrive in one MQTT data event; fragmented payloads are ignored. The applet has no applet-specific AT commands and does not automatically subscribe after reconnecting, so issue `AT+MQTTSUB` after connecting each time.
