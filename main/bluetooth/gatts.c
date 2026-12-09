#include "internal.h"

void bt_gatts_callback(esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if,
                       esp_ble_gatts_cb_param_t *param) {
  bt_connection_handle_event(event, param);

  if (bt_app_gatts_handler != NULL)
    bt_app_gatts_handler(event, gatts_if, param);

  if (event == ESP_GATTS_DISCONNECT_EVT) {
    bt_connection_notify_disconnected();
  }
}
