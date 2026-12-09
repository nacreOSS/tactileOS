#pragma once

#include "bluetooth.h"
#include "esp_gap_ble_api.h"

extern volatile bool bt_connected;
extern volatile bool bt_authenticated;
extern tactile_bluetooth_event_handler_t bt_app_event_handler;
extern tactile_bluetooth_gatts_handler_t bt_app_gatts_handler;

void bt_notify_app(tactile_bluetooth_event_t event);
esp_err_t bt_initialize(void);
esp_err_t bt_security_initialize(void);
void bt_security_handle_event(esp_gap_ble_cb_event_t event,
                              esp_ble_gap_cb_param_t *param);
esp_err_t bt_configure_advertising(
    const char *device_name, uint8_t *advertising_data,
    size_t advertising_data_length, uint8_t *scan_response_data,
    size_t scan_response_data_length,
    tactile_bluetooth_event_handler_t event_handler);
void bt_advertising_handle_event(esp_gap_ble_cb_event_t event,
                                 esp_ble_gap_cb_param_t *param);
void bt_start_advertising(void);
void bt_connection_handle_event(esp_gatts_cb_event_t event,
                                esp_ble_gatts_cb_param_t *param);
void bt_connection_notify_disconnected(void);
void bt_gap_callback(esp_gap_ble_cb_event_t event,
                     esp_ble_gap_cb_param_t *param);
void bt_gatts_callback(esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if,
                       esp_ble_gatts_cb_param_t *param);
