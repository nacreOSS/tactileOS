#include "internal.h"

#include "esp_bt.h"
#include "esp_log.h"

#define TAG "tactile_bluetooth"
#define MAX_LEGACY_ADV_DATA_LENGTH 31

static bool advertising_data_ready;
static bool scan_response_data_ready;
static bool advertising_configured;
static esp_ble_adv_params_t advertising_parameters = {
    .adv_int_min = 0x20,
    .adv_int_max = 0x30,
    .adv_type = ADV_TYPE_IND,
    .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
    .channel_map = ADV_CHNL_ALL,
    .adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
};

void bt_start_advertising(void) {
  if (!advertising_configured)
    return;
  const esp_err_t result = esp_ble_gap_start_advertising(&advertising_parameters);
  if (result != ESP_OK)
    ESP_LOGE(TAG, "Advertising start request failed: %s",
             esp_err_to_name(result));
}

esp_err_t bt_configure_advertising(
    const char *device_name, uint8_t *advertising_data,
    size_t advertising_data_length, uint8_t *scan_response_data,
    size_t scan_response_data_length,
    tactile_bluetooth_event_handler_t event_handler) {
  if (device_name == NULL || advertising_data == NULL ||
      scan_response_data == NULL || advertising_data_length == 0 ||
      scan_response_data_length == 0)
    return ESP_ERR_INVALID_ARG;
  if (advertising_data_length > MAX_LEGACY_ADV_DATA_LENGTH ||
      scan_response_data_length > MAX_LEGACY_ADV_DATA_LENGTH)
    return ESP_ERR_INVALID_SIZE;
  bt_app_event_handler = event_handler;
  advertising_data_ready = false;
  scan_response_data_ready = false;
  advertising_configured = false;
  esp_err_t result = esp_ble_gap_set_device_name(device_name);
  if (result != ESP_OK)
    return result;
  advertising_configured = true;
  result = esp_ble_gap_config_adv_data_raw(advertising_data,
                                           (uint32_t)advertising_data_length);
  if (result != ESP_OK) {
    advertising_configured = false;
    return result;
  }
  result = esp_ble_gap_config_scan_rsp_data_raw(
      scan_response_data, (uint32_t)scan_response_data_length);
  if (result != ESP_OK)
    advertising_configured = false;
  return result;
}

void bt_advertising_handle_event(esp_gap_ble_cb_event_t event,
                                 esp_ble_gap_cb_param_t *param) {
  switch (event) {
  case ESP_GAP_BLE_ADV_DATA_RAW_SET_COMPLETE_EVT:
    if (param->adv_data_raw_cmpl.status == ESP_BT_STATUS_SUCCESS)
      advertising_data_ready = true;
    else
      ESP_LOGE(TAG, "Advertising data setup failed: %d",
               param->adv_data_raw_cmpl.status);
    break;
  case ESP_GAP_BLE_SCAN_RSP_DATA_RAW_SET_COMPLETE_EVT:
    if (param->scan_rsp_data_raw_cmpl.status == ESP_BT_STATUS_SUCCESS)
      scan_response_data_ready = true;
    else
      ESP_LOGE(TAG, "Scan response setup failed: %d",
               param->scan_rsp_data_raw_cmpl.status);
    break;
  case ESP_GAP_BLE_ADV_START_COMPLETE_EVT:
    if (param->adv_start_cmpl.status == ESP_BT_STATUS_SUCCESS)
      ESP_LOGI(TAG, "Bluetooth advertising started");
    else
      ESP_LOGE(TAG, "Advertising start failed: %d",
               param->adv_start_cmpl.status);
    break;
  default:
    break;
  }
  if (advertising_data_ready && scan_response_data_ready) {
    advertising_data_ready = false;
    scan_response_data_ready = false;
    bt_start_advertising();
  }
}
