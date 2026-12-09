#include "internal.h"

#include "esp_bt.h"
#include "esp_log.h"

#define TAG "tactile_bluetooth"

esp_err_t bt_security_initialize(void) {
  uint8_t auth_mode = ESP_LE_AUTH_BOND;
  uint8_t io_capability = ESP_IO_CAP_NONE;
  uint8_t key_size = 16;
  uint8_t key_distribution = ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK;
  esp_err_t result = esp_ble_gap_set_security_param(
      ESP_BLE_SM_AUTHEN_REQ_MODE, &auth_mode, sizeof(auth_mode));
  if (result != ESP_OK)
    return result;
  result = esp_ble_gap_set_security_param(ESP_BLE_SM_IOCAP_MODE, &io_capability,
                                          sizeof(io_capability));
  if (result != ESP_OK)
    return result;
  result = esp_ble_gap_set_security_param(ESP_BLE_SM_MAX_KEY_SIZE, &key_size,
                                          sizeof(key_size));
  if (result != ESP_OK)
    return result;
  result = esp_ble_gap_set_security_param(
      ESP_BLE_SM_SET_INIT_KEY, &key_distribution, sizeof(key_distribution));
  if (result != ESP_OK)
    return result;
  return esp_ble_gap_set_security_param(
      ESP_BLE_SM_SET_RSP_KEY, &key_distribution, sizeof(key_distribution));
}

void bt_security_handle_event(esp_gap_ble_cb_event_t event,
                              esp_ble_gap_cb_param_t *param) {
  if (event == ESP_GAP_BLE_SEC_REQ_EVT) {
    const esp_err_t result =
        esp_ble_gap_security_rsp(param->ble_security.ble_req.bd_addr, true);
    if (result != ESP_OK)
      ESP_LOGE(TAG, "Security request response failed: %s",
               esp_err_to_name(result));
  } else if (event == ESP_GAP_BLE_AUTH_CMPL_EVT) {
    bt_authenticated = param->ble_security.auth_cmpl.success;
    if (bt_authenticated) {
      ESP_LOGI(TAG, "Bluetooth pairing and encryption succeeded");
      bt_notify_app(TACTILE_BLUETOOTH_AUTHENTICATED);
    } else {
      ESP_LOGE(TAG, "Bluetooth pairing failed, reason=0x%x",
               param->ble_security.auth_cmpl.fail_reason);
      bt_notify_app(TACTILE_BLUETOOTH_AUTHENTICATION_FAILED);
    }
  }
}
