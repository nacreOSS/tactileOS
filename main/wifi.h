#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "esp_err.h"

typedef void (*tactile_wifi_http_data_cb_t)(const char *data, size_t length,
                                            void *context);

// Initializes the shared Wi-Fi station and registers AT+CWJAP and AT+GET.
esp_err_t tactile_wifi_init(void);

// Starts an asynchronous station connection. Credentials are copied by ESP-IDF.
esp_err_t tactile_wifi_connect(const char *ssid, const char *password);
bool tactile_wifi_is_connected(void);

// Performs an HTTP GET. The callback receives response body chunks as text.
esp_err_t tactile_wifi_http_get(const char *url,
                                tactile_wifi_http_data_cb_t on_data,
                                void *context, int *status_code);
