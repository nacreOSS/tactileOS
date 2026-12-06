#include "bluetooth.h"

#include <string.h>

#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_gap_ble_api.h"
#include "esp_log.h"
#include "esp_event.h"
#include "nvs_flash.h"

#define TAG "tactile_bluetooth"
#define MAX_LEGACY_ADV_DATA_LENGTH 31

static bool advertising_data_ready;
static bool scan_response_data_ready;
static bool advertising_configured;
static volatile bool connected;
static volatile bool authenticated;
static tactile_bluetooth_event_handler_t app_event_handler;
static tactile_bluetooth_gatts_handler_t app_gatts_handler;

static esp_ble_adv_params_t advertising_parameters = {
    .adv_int_min = 0x20,
    .adv_int_max = 0x30,
    .adv_type = ADV_TYPE_IND,
    .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
    .channel_map = ADV_CHNL_ALL,
    .adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
};

static void notify_app(tactile_bluetooth_event_t event) {
  if (app_event_handler != NULL)
    app_event_handler(event);
}

static void start_advertising(void) {
  if (!advertising_configured)
    return;
  const esp_err_t result =
      esp_ble_gap_start_advertising(&advertising_parameters);
  if (result != ESP_OK) {
    ESP_LOGE(TAG, "Advertising start request failed: %s",
             esp_err_to_name(result));
  }
}

static void gap_callback(esp_gap_ble_cb_event_t event,
                         esp_ble_gap_cb_param_t *param) {
  switch (event) {
  case ESP_GAP_BLE_ADV_DATA_RAW_SET_COMPLETE_EVT:
    if (param->adv_data_raw_cmpl.status == ESP_BT_STATUS_SUCCESS) {
      advertising_data_ready = true;
    } else {
      ESP_LOGE(TAG, "Advertising data setup failed: %d",
               param->adv_data_raw_cmpl.status);
    }
    break;
  case ESP_GAP_BLE_SCAN_RSP_DATA_RAW_SET_COMPLETE_EVT:
    if (param->scan_rsp_data_raw_cmpl.status == ESP_BT_STATUS_SUCCESS) {
      scan_response_data_ready = true;
    } else {
      ESP_LOGE(TAG, "Scan response setup failed: %d",
               param->scan_rsp_data_raw_cmpl.status);
    }
    break;
  case ESP_GAP_BLE_ADV_START_COMPLETE_EVT:
    if (param->adv_start_cmpl.status == ESP_BT_STATUS_SUCCESS) {
      ESP_LOGI(TAG, "Bluetooth advertising started");
    } else {
      ESP_LOGE(TAG, "Advertising start failed: %d",
               param->adv_start_cmpl.status);
    }
    break;
  case ESP_GAP_BLE_SEC_REQ_EVT: {
    const esp_err_t result =
        esp_ble_gap_security_rsp(param->ble_security.ble_req.bd_addr, true);
    if (result != ESP_OK) {
      ESP_LOGE(TAG, "Security request response failed: %s",
               esp_err_to_name(result));
    }
    break;
  }
  case ESP_GAP_BLE_AUTH_CMPL_EVT:
    authenticated = param->ble_security.auth_cmpl.success;
    if (authenticated) {
      ESP_LOGI(TAG, "Bluetooth pairing and encryption succeeded");
      notify_app(TACTILE_BLUETOOTH_AUTHENTICATED);
    } else {
      ESP_LOGE(TAG, "Bluetooth pairing failed, reason=0x%x",
               param->ble_security.auth_cmpl.fail_reason);
      notify_app(TACTILE_BLUETOOTH_AUTHENTICATION_FAILED);
    }
    break;
  default:
    break;
  }

  if (advertising_data_ready && scan_response_data_ready) {
    advertising_data_ready = false;
    scan_response_data_ready = false;
    start_advertising();
  }
}

static void gatts_callback(esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if,
                           esp_ble_gatts_cb_param_t *param) {
  if (event == ESP_GATTS_CONNECT_EVT) {
    connected = true;
    authenticated = false;
    notify_app(TACTILE_BLUETOOTH_CONNECTED);
    const esp_err_t result =
        esp_ble_set_encryption(param->connect.remote_bda, ESP_BLE_SEC_ENCRYPT);
    if (result != ESP_OK) {
      ESP_LOGE(TAG, "Link encryption request failed: %s",
               esp_err_to_name(result));
    } else {
      ESP_LOGI(TAG, "Requested Bluetooth link encryption");
    }
  } else if (event == ESP_GATTS_DISCONNECT_EVT) {
    connected = false;
    authenticated = false;
  }

  if (app_gatts_handler != NULL)
    app_gatts_handler(event, gatts_if, param);

  if (event == ESP_GATTS_DISCONNECT_EVT) {
    notify_app(TACTILE_BLUETOOTH_DISCONNECTED);
    start_advertising();
  }
}

static esp_err_t initialize_nvs(void) {
  esp_err_t result = nvs_flash_init();
  if (result == ESP_ERR_NVS_NO_FREE_PAGES ||
      result == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    result = nvs_flash_erase();
    if (result != ESP_OK)
      return result;
    result = nvs_flash_init();
  }
  return result;
}

esp_err_t tactile_bluetooth_init(void) {
  esp_err_t result = initialize_nvs();
  if (result != ESP_OK)
    return result;

  result = esp_event_loop_create_default();
  if (result != ESP_OK && result != ESP_ERR_INVALID_STATE)
    return result;

  esp_bt_controller_config_t controller_config =
      BT_CONTROLLER_INIT_CONFIG_DEFAULT();
  result = esp_bt_controller_init(&controller_config);
  if (result != ESP_OK)
    return result;
  result = esp_bt_controller_enable(controller_config.mode);
  if (result != ESP_OK)
    return result;
  result = esp_bluedroid_init();
  if (result != ESP_OK)
    return result;
  result = esp_bluedroid_enable();
  if (result != ESP_OK)
    return result;

  result = esp_ble_gap_register_callback(gap_callback);
  if (result != ESP_OK)
    return result;
  result = esp_ble_gatts_register_callback(gatts_callback);
  if (result != ESP_OK)
    return result;

  uint8_t auth_mode = ESP_LE_AUTH_BOND;
  uint8_t io_capability = ESP_IO_CAP_NONE;
  uint8_t key_size = 16;
  uint8_t key_distribution = ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK;
  result = esp_ble_gap_set_security_param(ESP_BLE_SM_AUTHEN_REQ_MODE,
                                          &auth_mode, sizeof(auth_mode));
  if (result != ESP_OK)
    return result;
  result = esp_ble_gap_set_security_param(ESP_BLE_SM_IOCAP_MODE,
                                          &io_capability,
                                          sizeof(io_capability));
  if (result != ESP_OK)
    return result;
  result = esp_ble_gap_set_security_param(ESP_BLE_SM_MAX_KEY_SIZE,
                                          &key_size, sizeof(key_size));
  if (result != ESP_OK)
    return result;
  result = esp_ble_gap_set_security_param(ESP_BLE_SM_SET_INIT_KEY,
                                          &key_distribution,
                                          sizeof(key_distribution));
  if (result != ESP_OK)
    return result;
  result = esp_ble_gap_set_security_param(ESP_BLE_SM_SET_RSP_KEY,
                                          &key_distribution,
                                          sizeof(key_distribution));
  if (result != ESP_OK)
    return result;

  ESP_LOGI(TAG, "Bluetooth runtime initialized");
  return ESP_OK;
}

esp_err_t tactile_bluetooth_register_gatts_handler(
    tactile_bluetooth_gatts_handler_t handler) {
  if (handler == NULL)
    return ESP_ERR_INVALID_ARG;
  if (app_gatts_handler != NULL)
    return ESP_ERR_INVALID_STATE;
  app_gatts_handler = handler;
  return ESP_OK;
}

esp_err_t tactile_bluetooth_advertise(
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

  app_event_handler = event_handler;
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
  result = esp_ble_gap_config_scan_rsp_data_raw(scan_response_data,
                                                (uint32_t)scan_response_data_length);
  if (result != ESP_OK) {
    advertising_configured = false;
    return result;
  }

  return ESP_OK;
}

bool tactile_bluetooth_is_connected(void) { return connected; }

bool tactile_bluetooth_is_authenticated(void) { return authenticated; }
