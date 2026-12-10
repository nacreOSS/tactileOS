#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

// Initializes the shared Wi-Fi station and registers its AT commands.
esp_err_t tactile_wifi_init(void);

// Starts an asynchronous station connection. Credentials are copied by ESP-IDF.
esp_err_t tactile_wifi_connect(const char *ssid, const char *password);
// Stores one credential pair in NVS for later reconnection.
esp_err_t tactile_wifi_save_credentials(const char *ssid,
                                         const char *password);
// Reconnects with the single credential pair stored in NVS.
esp_err_t tactile_wifi_reconnect(void);
bool tactile_wifi_is_connected(void);
