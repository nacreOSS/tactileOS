# Networking

The networking services are in `main/network/`. Wi-Fi handles the station interface and credentials. HTTP/S and MQTT are separate clients that use the shared Wi-Fi connection. Their applet APIs are declared in `wifi.h`, `http.h`, and `mqtt.h` in that directory.

## Wi-Fi station

Wi-Fi starts in station mode. The current firmware has no AP mode command; AP and AP+station support are planned as an extension to the network module.

### Connect and reconnect

```text
AT+CWJAP=<ssid>,<password>
```

This saves the one credential pair in NVS and begins an asynchronous connection. A successful command returns `OK` when `esp_wifi_connect()` accepts the request. Later events report association, IP assignment, or disconnect reason.

Reconnect after disconnect or reboot with either:

```text
AT+CWJAP
AT+CWRECONN
```

The firmware does not currently run its own disconnect retry/backoff loop. Call one of the reconnect commands when needed. If no saved pair exists, reconnect returns `NO_SAVED_WIFI_CREDENTIALS`.

Query:

```text
AT+CWJAP?
```

The response contains the configured SSID, the ESP32 station-interface MAC, and `CONNECTED` or `DISCONNECTED`; it never includes the password. A newly supplied password is saved before connection success is known.

An empty password selects open authentication. A non-empty password sets a WPA2 authentication threshold. If the station reports reason 201, it did not find a matching AP during scanning; verify SSID spelling, range, band, and router security settings.

Credentials are stored in the `wifi` NVS namespace as `ssid` and `password`, replacing the single previous slot. NVS encryption is not enabled by the current project defaults; treat device flash and serial access accordingly.

## HTTP and HTTPS

```text
AT+HTTPCGET=<url>
```

The URL scheme determines transport. `http://` makes a plain-text HTTP request; `https://` enables TLS and certificate verification through the ESP-IDF certificate bundle. The system clock starts unset on a cold boot, so secure requests use SNTP (`pool.ntp.org`) and wait up to 15 seconds if time must be synchronized.

The command performs a synchronous GET with a 15-second client timeout. While it is running, UART command processing is blocked. The body is streamed in chunks and sanitized for readable terminal output, followed by the HTTP status code. A non-2xx HTTP response still has a valid status code; transport errors return `HTTP_GET_FAILED`.

Applet API:

```c
#include "http.h"

static void on_body(const char *data, size_t length, void *context) {
  // Consume this response chunk before the callback returns.
}

int status_code = 0;
esp_err_t result = tactile_http_get(url, on_body, NULL, &status_code);
```

The call is synchronous. The data callback runs during the request and receives a pointer valid for that callback only. Check `tactile_wifi_is_connected()` first if the applet wants an early offline check.

## MQTT

The firmware supports one active MQTT client. Connection is asynchronous after the AT command returns. URI credentials are accepted in the standard form:

```text
AT+MQTTCONNECT=mqtts://username:password@broker.example:8883
```

Use `mqtts://` for certificate-verified TLS. MQTT TLS uses the same SNTP time-sync helper as HTTPS. `mqtt://` is unencrypted and should only be used on a trusted network.

Typical session:

```text
AT+MQTTCONNECT=mqtts://user:password@broker.example:8883
AT+MQTT?
AT+MQTTSUB=sensors/temperature,0
AT+MQTTPUB=sensors/temperature,21.5
AT+MQTTUNSUB=sensors/temperature
AT+MQTTDISCONNECT
```

`MQTT?` reports `STOPPED`, `CONNECTING`, or `CONNECTED`. Subscribe accepts QoS 0, 1, or 2. The AT publish command uses QoS 0 with retain disabled; the C API supports choosing QoS and retain. Incoming messages appear as `+MQTT:DATA:<msg_id>,<offset>/<total>,"<topic>","<payload>"`. Quote and backslash characters are escaped; non-printable bytes become `?`. For a fragmented message, only the first fragment carries a topic; subsequent fragments share its message ID and carry increasing offsets.

Applet API:

```c
#include "mqtt.h"

static void on_message(const char *topic, size_t topic_length,
                       const char *payload, size_t payload_length,
                       size_t offset, size_t total_length, void *context) {
  // This callback runs on the MQTT event task. Handle fragments and return
  // promptly; topic is present on the first fragment only.
}

tactile_mqtt_set_message_handler(on_message, applet_context);
esp_err_t result = tactile_mqtt_connect("mqtts://broker.example:8883");
```

The callback pointers and context must remain valid while registered. Publish, subscribe, and unsubscribe APIs return the ESP-MQTT message identifier, or a negative value on failure. `tactile_mqtt_disconnect()` stops and destroys the active client.

## Adafruit IO example

For a feed named/keyed `control`, Adafruit IO's broker URI and feed topic follow this shape:

Adafruit IO recommends TLS on port 8883. See its [MQTT API reference](https://io.adafruit.com/api/docs/mqtt.html) for connection details, feed topic formats, and `/get` behavior.

```text
AT+MQTTCONNECT=mqtts://YOUR_USERNAME:YOUR_AIO_KEY@io.adafruit.com:8883
AT+MQTTSUB=YOUR_USERNAME/feeds/control,0
```

To publish a new value:

```text
AT+MQTTPUB=YOUR_USERNAME/feeds/control,1
```

To request the last value retained by Adafruit IO's feed service, subscribe to the feed and publish to its `/get` topic:

```text
AT+MQTTPUB=YOUR_USERNAME/feeds/control/get,0
```

Keep the AIO key private. The AT echo does not echo URI parameters, but anyone with physical access to the serial session can still issue commands or observe returned feed data.
