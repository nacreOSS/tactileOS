# Creating an Applet

An applet is a small firmware module selected at build time. It implements a `tactile_applet_t`, initializes its hardware in `start()`, and may register AT commands. Use this guide to add a new applet without changing the shared UART, Bluetooth, Wi-Fi, HTTP, or MQTT runtime.

## 1. Add source and header files

Create `main/applets/my_sensor.c` and `main/applets/my_sensor.h`:

```c
// main/applets/my_sensor.h
#pragma once

#include "applet.h"

extern const tactile_applet_t my_sensor_applet;
```

The source implements its command handlers and start function:

```c
// main/applets/my_sensor.c
#include "my_sensor.h"

#include <string.h>

#include "at.h"
#include "esp_err.h"

static void handle_read_command(const char *arguments) {
  if (strcmp(arguments, "?") == 0) {
    // Print a query result with at_write_unsolicited().
    at_write_unsolicited("\r\n+READ:ready\r\n");
    at_respond_ok();
    return;
  }

  if (arguments[0] != '\0') {
    at_respond_error("INVALID_READ_ARGUMENT");
    return;
  }

  // Read a sensor or perform an action here.
  at_respond_ok();
}

static esp_err_t my_sensor_start(void) {
  // Configure applet-owned hardware first.
  esp_err_t result = at_register_command("READ", handle_read_command);
  if (result != ESP_OK)
    return result;

  // Create any long-running FreeRTOS tasks here.
  return ESP_OK;
}

const tactile_applet_t my_sensor_applet = {
    .name = "my_sensor",
    .start = my_sensor_start,
};
```

The parser passes the original-case text after `=` to the handler, or an empty string when `=` is absent. For a query such as `AT+READ?`, the handler receives `"?"`. Command names may contain letters and digits, must be shorter than 16 characters, and are matched without case sensitivity.

## 2. Add the menuconfig choice

Add a boolean entry to `main/Kconfig.projbuild` inside the `TACTILEOS_STARTUP_APPLET` choice:

```kconfig
config TACTILEOS_APPLET_MY_SENSOR
    bool "My sensor"
```

The existing choice already provides the menu and is exclusive: exactly one startup applet is selected.

## 3. Add the startup selection

In `main/applets.c`, include the header and add a matching preprocessor branch:

```c
#elif CONFIG_TACTILEOS_APPLET_MY_SENSOR
#include "applets/my_sensor.h"
#define STARTUP_APPLET my_sensor_applet
```

Keep the branch within the existing `#if`/`#elif` chain, before the final `#error`.

## 4. Add the source to CMake

Add the source file to `SRCS` in `main/CMakeLists.txt`:

```cmake
"applets/my_sensor.c"
```

If the applet includes a component header that the main component does not already require, add that component to `REQUIRES`. Shared network headers are available through the `network` include directory. Add third-party managed dependencies to `main/idf_component.yml`.

## 5. Configure, build, and flash

```sh
idf.py menuconfig
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

Choose **tactileOS → Startup applet → My sensor**. Rebuild after changing this selection; applets are not dynamically loaded at runtime.

## Using shared services

### AT commands

Include `at.h`. Register commands from the applet's `start()` and check every result. The registry capacity is 16 commands total, including core network commands and applet commands. Use unique names and short error identifiers. Only handlers should write command responses; use `at_respond_ok()`, `at_respond_error()`, and `at_write_unsolicited()`.

### Bluetooth

Bluetooth is initialized before the applet starts. Include `bluetooth.h` when needed. HID applets typically register their GATTS handler with `tactile_bluetooth_register_gatts_handler()` and initialize their HID profile with ESP-IDF's HID APIs. Advertising should use `tactile_bluetooth_advertise()` so the shared security and link state are maintained.

### Wi-Fi

Include `wifi.h`:

```c
esp_err_t result = tactile_wifi_connect(ssid, password);
if (tactile_wifi_is_connected()) {
  // The station has received an IP address.
}
```

`tactile_wifi_connect()` starts an asynchronous connection but does not persist credentials. Call `tactile_wifi_save_credentials()` separately if the applet wants to update the single saved slot, and `tactile_wifi_reconnect()` to use that slot.

### HTTP

Include `http.h` and call `tactile_http_get()`. The call is synchronous; its data callback receives response chunks before the function returns. The URL can use `http://` or `https://`; HTTPS validates the server certificate and ensures system time is available.

### MQTT

Include `mqtt.h`. Set an optional message callback, connect to an `mqtt://` or `mqtts://` URI, then call publish/subscribe/unsubscribe APIs. The message callback runs on the MQTT event task and receives topic/payload pointer-length pairs plus fragment offset and total length. On fragmented data, only the first event carries a topic. Keep callbacks short and copy any data that must outlive the callback.

## Design and resource notes

- Keep `start()` short. Create a task for periodic or blocking work rather than waiting indefinitely during startup.
- Check GPIO, ADC, task-creation, and registration errors and return the first failure from `start()`.
- Keep applet-specific state `static` to its module and avoid conflicting with other hardware used by the selected applet.
- Register no more commands than the shared registry can hold. Existing services use nine extension entries before applet commands.
- Store data passed to asynchronous callbacks/tasks when it must outlive the current call. UART parser arguments point into a line buffer and are not persistent storage.
- Use the AT query convention (`AT+NAME?`) for state/configuration and document parameter ranges in a dedicated applet page.
- Update [[Applet Examples]] and create a page for the new applet with wiring, command usage, and troubleshooting.
