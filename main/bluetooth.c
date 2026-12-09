#include "bluetooth.h"

#include "bluetooth/internal.h"

volatile bool bt_connected;
volatile bool bt_authenticated;
tactile_bluetooth_event_handler_t bt_app_event_handler;
tactile_bluetooth_gatts_handler_t bt_app_gatts_handler;

void bt_notify_app(tactile_bluetooth_event_t event) {
  if (bt_app_event_handler != NULL)
    bt_app_event_handler(event);
}

esp_err_t tactile_bluetooth_init(void) { return bt_initialize(); }

esp_err_t tactile_bluetooth_register_gatts_handler(
    tactile_bluetooth_gatts_handler_t handler) {
  if (handler == NULL)
    return ESP_ERR_INVALID_ARG;
  if (bt_app_gatts_handler != NULL)
    return ESP_ERR_INVALID_STATE;
  bt_app_gatts_handler = handler;
  return ESP_OK;
}

esp_err_t tactile_bluetooth_advertise(
    const char *device_name, uint8_t *advertising_data,
    size_t advertising_data_length, uint8_t *scan_response_data,
    size_t scan_response_data_length,
    tactile_bluetooth_event_handler_t event_handler) {
  return bt_configure_advertising(
      device_name, advertising_data, advertising_data_length,
      scan_response_data, scan_response_data_length, event_handler);
}

bool tactile_bluetooth_is_connected(void) { return bt_connected; }

bool tactile_bluetooth_is_authenticated(void) { return bt_authenticated; }
