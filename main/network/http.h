#pragma once

#include <stddef.h>

#include "esp_err.h"

typedef void (*tactile_http_data_cb_t)(const char *data, size_t length,
                                       void *context);

esp_err_t tactile_http_init(void);
esp_err_t tactile_http_get(const char *url, tactile_http_data_cb_t on_data,
                           void *context, int *status_code);
