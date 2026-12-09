#include "internal.h"

#include "esp_bt.h"
#include "esp_log.h"

#define TAG "tactile_bluetooth"

void bt_connection_handle_event(esp_gatts_cb_event_t event,
                                esp_ble_gatts_cb_param_t *param) {
  if (event == ESP_GATTS_CONNECT_EVT) {
    bt_connected = true;
    bt_authenticated = false;
    bt_notify_app(TACTILE_BLUETOOTH_CONNECTED);
    const esp_err_t result =
        esp_ble_set_encryption(param->connect.remote_bda, ESP_BLE_SEC_ENCRYPT);
    if (result != ESP_OK)
      ESP_LOGE(TAG, "Link encryption request failed: %s",
               esp_err_to_name(result));
    else
      ESP_LOGI(TAG, "Requested Bluetooth link encryption");
  } else if (event == ESP_GATTS_DISCONNECT_EVT) {
    bt_connected = false;
    bt_authenticated = false;
  }
}

void bt_connection_notify_disconnected(void) {
  bt_notify_app(TACTILE_BLUETOOTH_DISCONNECTED);
  bt_start_advertising();
}
