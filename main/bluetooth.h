#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"
#include "esp_gatts_api.h"

typedef enum {
  TACTILE_BLUETOOTH_CONNECTED,
  TACTILE_BLUETOOTH_DISCONNECTED,
  TACTILE_BLUETOOTH_AUTHENTICATED,
  TACTILE_BLUETOOTH_AUTHENTICATION_FAILED,
} tactile_bluetooth_event_t;

typedef void (*tactile_bluetooth_event_handler_t)(
    tactile_bluetooth_event_t event);
typedef void (*tactile_bluetooth_gatts_handler_t)(
    esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if,
    esp_ble_gatts_cb_param_t *param);

esp_err_t tactile_bluetooth_init(void);
esp_err_t tactile_bluetooth_register_gatts_handler(
    tactile_bluetooth_gatts_handler_t handler);
esp_err_t
tactile_bluetooth_advertise(const char *device_name, uint8_t *advertising_data,
                            size_t advertising_data_length,
                            uint8_t *scan_response_data,
                            size_t scan_response_data_length,
                            tactile_bluetooth_event_handler_t event_handler);

bool tactile_bluetooth_is_connected(void);
bool tactile_bluetooth_is_authenticated(void);
