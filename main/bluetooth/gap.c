#include "internal.h"

void bt_gap_callback(esp_gap_ble_cb_event_t event,
                     esp_ble_gap_cb_param_t *param) {
  bt_advertising_handle_event(event, param);
  bt_security_handle_event(event, param);
}
