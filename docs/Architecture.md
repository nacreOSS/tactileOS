# Architecture

## Project layout

```text
main/
  main.c                 firmware entry point and UART byte loop
  at.c                   UART line receiver
  at/                    command dispatch, registry, built-ins, responses
  bluetooth.c            shared Bluetooth facade
  bluetooth/             controller, Bluedroid, GAP/GATT, security, links
  network/
    wifi.c               station mode, credentials, Wi-Fi status
    http.c               HTTP/S GET client and AT command
    mqtt.c               MQTT client, AT commands, applet API
    time_sync.c          SNTP time setup used for TLS verification
    internal.h           private network helpers shared by clients
  applet.h               common applet descriptor
  applets.c              selects and starts the configured applet
  applets/               built-in applets
```

## Startup order

`app_main()` configures shared GPIO outputs and UART0, initializes the AT command registry, then starts Bluetooth. Bluetooth initialization also initializes NVS. Next, Wi-Fi, HTTP, and MQTT initialize and register their AT commands. Finally, `applets.c` starts the one applet selected in menuconfig. The main task then reads UART0 bytes and passes them to the AT line parser.

An individual network initialization error is logged, while startup continues to the applet. A command for a failed service may still be registered but return a service error when invoked.

## Applet model

An applet is a `tactile_applet_t` containing a name and a startup function:

```c
typedef struct {
  const char *name;
  esp_err_t (*start)(void);
} tactile_applet_t;
```

The startup function initializes applet-owned hardware/tasks and registers AT extensions. It returns `ESP_OK` on success or an ESP error on failure. Applets use shared Bluetooth and network modules instead of initializing those stacks independently. See [[Creating an Applet]].

Only one example applet is selected at a time because each BLE HID example owns the HID device profile and advertises as a different peripheral.

## Shared services

### AT service

The parser collects a line, normalizes command names for dispatch, preserves argument case, and invokes a built-in handler or registered extension. The command registry is reset by `at_init()` and currently supports up to 16 extensions. See [[AT Commands]].

### Bluetooth service

The shared Bluetooth service initializes BLE and exposes helpers for advertising, authentication state, and routing GATTS events. A BLE applet supplies its HID/GATT handler and device advertisement. Bluetooth and Wi-Fi can be active together; the ESP32 shares radio time between them.

### Network services

- `network/wifi.c` owns station setup, a single NVS credential slot, connection status, and `CWJAP`/`CWRECONN` commands.
- `network/http.c` owns GET requests for both HTTP and HTTPS. Applets use `network/http.h`.
- `network/mqtt.c` owns a single MQTT client instance, AT commands, and an applet API in `network/mqtt.h`.
- `network/time_sync.c` obtains system time with SNTP before a TLS client validates certificates.

The network modules are separate so a future Wi-Fi AP or AP+station mode can be added without folding HTTP and MQTT into the Wi-Fi driver module.

## Build integration

`main/CMakeLists.txt` lists source files and ESP-IDF components. `main/idf_component.yml` declares managed components such as `espressif/mqtt`. `main/Kconfig.projbuild` defines the startup applet choice. To add an applet, update the Kconfig choice, `applets.c`, and `main/CMakeLists.txt`; see [[Creating an Applet]].
