#include "internal.h"

#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"

#define TAG "tactile_bluetooth"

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

esp_err_t bt_initialize(void) {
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
  result = esp_ble_gap_register_callback(bt_gap_callback);
  if (result != ESP_OK)
    return result;
  result = esp_ble_gatts_register_callback(bt_gatts_callback);
  if (result != ESP_OK)
    return result;
  result = bt_security_initialize();
  if (result != ESP_OK)
    return result;
  ESP_LOGI(TAG, "Bluetooth runtime initialized");
  return ESP_OK;
}
