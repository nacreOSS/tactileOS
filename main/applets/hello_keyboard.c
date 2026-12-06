#include "hello_keyboard.h"

#include <stdbool.h>
#include <stddef.h>
#include <inttypes.h>
#include <stdint.h>
#include <string.h>

#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_err.h"
#include "esp_event.h"
#include "esp_gap_ble_api.h"
#include "esp_hid_common.h"
#include "esp_hidd.h"
#include "esp_hidd_gatts.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"

#define TAG "hello_keyboard"

static esp_hidd_dev_t *hid_device;
static TaskHandle_t keyboard_task_handle;
static bool host_authenticated;
static uint32_t scheduled_delay_ms;
static char scheduled_text[128];

static const uint8_t keyboard_report_map[] = {
    0x05, 0x01, 0x09, 0x06, 0xA1, 0x01, 0x85, 0x01, 0x05, 0x07, 0x19,
    0xE0, 0x29, 0xE7, 0x15, 0x00, 0x25, 0x01, 0x75, 0x01, 0x95, 0x08,
    0x81, 0x02, 0x95, 0x01, 0x75, 0x08, 0x81, 0x03, 0x95, 0x05, 0x75,
    0x01, 0x05, 0x08, 0x19, 0x01, 0x29, 0x05, 0x91, 0x02, 0x95, 0x01,
    0x75, 0x03, 0x91, 0x03, 0x95, 0x06, 0x75, 0x08, 0x15, 0x00, 0x25,
    0x65, 0x05, 0x07, 0x19, 0x00, 0x29, 0x65, 0x81, 0x00, 0xC0,
};

static esp_hid_raw_report_map_t report_maps[] = {
    {.data = keyboard_report_map, .len = sizeof(keyboard_report_map)},
};

static const esp_hid_device_config_t hid_config = {
    .vendor_id = 0x303A,
    .product_id = 0x0001,
    .version = 0x0100,
    .device_name = "tactileOS Keyboard",
    .manufacturer_name = "tactileOS",
    .serial_number = "tactileOS-001",
    .report_maps = report_maps,
    .report_maps_len = 1,
};

static uint8_t advertising_data[] = {
    0x02, 0x01, 0x06,             // General discoverable, no BR/EDR.
    0x03, 0x03, 0x12, 0x18,       // Complete 16-bit UUID list: HID service.
    0x03, 0x19, 0xC1, 0x03,       // Appearance: keyboard.
};

static uint8_t scan_response_data[] = {
    0x13, 0x09,                   // Complete local name, 18 bytes.
    't', 'a', 'c', 't', 'i', 'l', 'e', 'O', 'S', ' ',
    'K', 'e', 'y', 'b', 'o', 'a', 'r', 'd',
};

static bool advertising_data_ready;
static bool scan_response_data_ready;

static esp_ble_adv_params_t advertising_parameters = {
    .adv_int_min = 0x20,
    .adv_int_max = 0x30,
    .adv_type = ADV_TYPE_IND,
    .own_addr_type = BLE_ADDR_TYPE_PUBLIC,
    .channel_map = ADV_CHNL_ALL,
    .adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
};

static void start_advertising(void) {
  const esp_err_t result =
      esp_ble_gap_start_advertising(&advertising_parameters);
  if (result != ESP_OK) {
    ESP_LOGE(TAG, "BLE advertising start failed: %s", esp_err_to_name(result));
  }
}

static void gatts_callback(esp_gatts_cb_event_t event, esp_gatt_if_t gatts_if,
                           esp_ble_gatts_cb_param_t *param) {
  if (event == ESP_GATTS_CONNECT_EVT) {
    host_authenticated = false;
    const esp_err_t result =
        esp_ble_set_encryption(param->connect.remote_bda, ESP_BLE_SEC_ENCRYPT);
    if (result != ESP_OK) {
      ESP_LOGE(TAG, "BLE encryption request failed: %s",
               esp_err_to_name(result));
    } else {
      ESP_LOGI(TAG, "Requested BLE link encryption");
    }
  }

  esp_hidd_gatts_event_handler(event, gatts_if, param);
}

static void gap_callback(esp_gap_ble_cb_event_t event,
                         esp_ble_gap_cb_param_t *param) {
  switch (event) {
  case ESP_GAP_BLE_ADV_DATA_RAW_SET_COMPLETE_EVT:
    if (param->adv_data_raw_cmpl.status == ESP_BT_STATUS_SUCCESS) {
      advertising_data_ready = true;
    } else {
      ESP_LOGE(TAG, "BLE advertising data setup failed: %d",
               param->adv_data_raw_cmpl.status);
    }
    break;
  case ESP_GAP_BLE_SCAN_RSP_DATA_RAW_SET_COMPLETE_EVT:
    if (param->scan_rsp_data_raw_cmpl.status == ESP_BT_STATUS_SUCCESS) {
      scan_response_data_ready = true;
    } else {
      ESP_LOGE(TAG, "BLE scan response setup failed: %d",
               param->scan_rsp_data_raw_cmpl.status);
    }
    break;
  case ESP_GAP_BLE_ADV_START_COMPLETE_EVT:
    if (param->adv_start_cmpl.status == ESP_BT_STATUS_SUCCESS) {
      ESP_LOGI(TAG, "Advertising as tactileOS Keyboard");
    } else {
      ESP_LOGE(TAG, "BLE advertising start failed: %d",
               param->adv_start_cmpl.status);
    }
    break;
  case ESP_GAP_BLE_SEC_REQ_EVT:
    esp_ble_gap_security_rsp(param->ble_security.ble_req.bd_addr, true);
    break;
  case ESP_GAP_BLE_AUTH_CMPL_EVT:
    host_authenticated = param->ble_security.auth_cmpl.success;
    if (host_authenticated) {
      ESP_LOGI(TAG, "BLE pairing and encryption succeeded");
    } else {
      ESP_LOGE(TAG, "BLE pairing failed, reason=0x%x",
               param->ble_security.auth_cmpl.fail_reason);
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

static uint8_t key_modifier(char ch) {
  if (ch >= 'A' && ch <= 'Z')
    return 0x02;
  switch (ch) {
  case '!': case '@': case '#': case '$': case '%': case '^': case '&':
  case '*': case '(': case ')': case '_': case '+': case '{': case '}':
  case '|': case ':': case '"': case '~': case '<': case '>': case '?':
    return 0x02;
  }
  return 0;
}

static uint8_t key_usage(char ch) {
  if (ch >= 'a' && ch <= 'z')
    return (uint8_t)(4 + ch - 'a');
  if (ch >= 'A' && ch <= 'Z')
    return (uint8_t)(4 + ch - 'A');
  if (ch == ' ')
    return 0x2c;
  if (ch >= '1' && ch <= '9')
    return (uint8_t)(0x1e + ch - '1');
  if (ch == '0')
    return 0x27;
  switch (ch) {
  case '!': return 0x1e;
  case '@': return 0x1f;
  case '#': return 0x20;
  case '$': return 0x21;
  case '%': return 0x22;
  case '^': return 0x23;
  case '&': return 0x24;
  case '*': return 0x25;
  case '(': return 0x26;
  case ')': return 0x27;
  case '-': case '_': return 0x2d;
  case '=': case '+': return 0x2e;
  case '[': case '{': return 0x2f;
  case ']': case '}': return 0x30;
  case '\\': case '|': return 0x31;
  case ';': case ':': return 0x33;
  case '\'': case '"': return 0x34;
  case '`': case '~': return 0x35;
  case ',': case '<': return 0x36;
  case '.': case '>': return 0x37;
  case '/': case '?': return 0x38;
  default: return 0;
  }
}

static void send_character(char ch) {
  if (!host_authenticated || !esp_hidd_dev_connected(hid_device))
    return;
  const uint8_t usage = key_usage(ch);
  if (usage == 0 && ch != '\0') {
    ESP_LOGW(TAG, "Skipping unsupported character 0x%02x",
             (unsigned char)ch);
    return;
  }
  uint8_t report[8] = {key_modifier(ch), 0, usage, 0, 0, 0, 0, 0};
  if (esp_hidd_dev_input_set(hid_device, 0, 1, report, sizeof(report)) !=
      ESP_OK)
    return;
  vTaskDelay(pdMS_TO_TICKS(60));
  uint8_t release_report[8] = {0};
  if (esp_hidd_dev_connected(hid_device)) {
    esp_hidd_dev_input_set(hid_device, 0, 1, release_report,
                           sizeof(release_report));
  }
  vTaskDelay(pdMS_TO_TICKS(60));
}

static void keyboard_task(void *arg) {
  (void)arg;
  const uint32_t delay_ms = scheduled_delay_ms;
  char text[sizeof(scheduled_text)];
  memcpy(text, scheduled_text, sizeof(text));
  ESP_LOGI(TAG, "Typing scheduled in %" PRIu32 " ms", delay_ms);
  vTaskDelay(pdMS_TO_TICKS(delay_ms));
  ESP_LOGI(TAG, "Typing requested text");
  for (size_t i = 0; text[i] != '\0'; ++i) {
    if (!host_authenticated || !esp_hidd_dev_connected(hid_device))
      break;
    send_character(text[i]);
  }
  keyboard_task_handle = NULL;
  vTaskDelete(NULL);
}

hello_keyboard_type_result_t hello_keyboard_schedule_type(uint32_t delay_ms,
                                                          const char *text) {
  if (!host_authenticated || !esp_hidd_dev_connected(hid_device))
    return HELLO_KEYBOARD_TYPE_NOT_AUTHENTICATED;
  if (keyboard_task_handle != NULL)
    return HELLO_KEYBOARD_TYPE_BUSY;

  const char *typing_text = text != NULL ? text : "Hello World";
  const size_t text_len = strnlen(typing_text, sizeof(scheduled_text));
  if (text_len >= sizeof(scheduled_text))
    return HELLO_KEYBOARD_TYPE_TASK_FAILED;

  memcpy(scheduled_text, typing_text, text_len + 1);
  scheduled_delay_ms = delay_ms;
  if (xTaskCreate(keyboard_task, "keyboard", 3072, NULL, 5,
                  &keyboard_task_handle) != pdPASS) {
    keyboard_task_handle = NULL;
    return HELLO_KEYBOARD_TYPE_TASK_FAILED;
  }
  return HELLO_KEYBOARD_TYPE_OK;
}

static void hid_callback(void *handler_args, esp_event_base_t base, int32_t id,
                         void *event_data) {
  (void)handler_args;
  (void)base;
  const esp_hidd_event_t event = (esp_hidd_event_t)id;
  esp_hidd_event_data_t *data = event_data;

  switch (event) {
  case ESP_HIDD_START_EVENT:
    ESP_LOGI(TAG, "BLE HID profile ready");
    break;
  case ESP_HIDD_CONNECT_EVENT:
    ESP_LOGI(TAG, "BLE host connected");
    break;
  case ESP_HIDD_DISCONNECT_EVENT:
    ESP_LOGI(TAG, "BLE host disconnected");
    host_authenticated = false;
    if (keyboard_task_handle != NULL) {
      vTaskDelete(keyboard_task_handle);
      keyboard_task_handle = NULL;
    }
    start_advertising();
    break;
  case ESP_HIDD_STOP_EVENT:
    ESP_LOGI(TAG, "BLE HID stopped");
    break;
  default:
    (void)data;
    break;
  }
}

void hello_keyboard_init(void) {
  esp_err_t result = nvs_flash_init();
  if (result == ESP_ERR_NVS_NO_FREE_PAGES ||
      result == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    ESP_ERROR_CHECK(nvs_flash_erase());
    result = nvs_flash_init();
  }
  ESP_ERROR_CHECK(result);
    ESP_ERROR_CHECK(esp_event_loop_create_default());

  esp_bt_controller_config_t controller_config =
      BT_CONTROLLER_INIT_CONFIG_DEFAULT();
  ESP_ERROR_CHECK(esp_bt_controller_init(&controller_config));
  ESP_ERROR_CHECK(esp_bt_controller_enable(controller_config.mode));
  ESP_ERROR_CHECK(esp_bluedroid_init());
  ESP_ERROR_CHECK(esp_bluedroid_enable());
  ESP_ERROR_CHECK(esp_ble_gap_register_callback(gap_callback));
  ESP_ERROR_CHECK(esp_ble_gatts_register_callback(gatts_callback));

  ESP_ERROR_CHECK(esp_ble_gap_set_device_name("tactileOS Keyboard"));
  result = esp_ble_gap_config_adv_data_raw(advertising_data,
                                           sizeof(advertising_data));
  if (result != ESP_OK) {
    ESP_LOGE(TAG, "BLE advertising data configuration request failed: %s",
             esp_err_to_name(result));
    return;
  }
  result = esp_ble_gap_config_scan_rsp_data_raw(scan_response_data,
                                                sizeof(scan_response_data));
  if (result != ESP_OK) {
    ESP_LOGE(TAG, "BLE scan response configuration request failed: %s",
             esp_err_to_name(result));
    return;
  }

  ESP_ERROR_CHECK(esp_ble_gap_set_security_param(ESP_BLE_SM_AUTHEN_REQ_MODE,
                                                 &(uint8_t){ESP_LE_AUTH_BOND},
                                                 sizeof(uint8_t)));
  ESP_ERROR_CHECK(esp_ble_gap_set_security_param(
      ESP_BLE_SM_IOCAP_MODE, &(uint8_t){ESP_IO_CAP_NONE}, sizeof(uint8_t)));
  ESP_ERROR_CHECK(esp_ble_gap_set_security_param(
      ESP_BLE_SM_MAX_KEY_SIZE, &(uint8_t){16}, sizeof(uint8_t)));
  uint8_t key_distribution = ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK;
  ESP_ERROR_CHECK(esp_ble_gap_set_security_param(
      ESP_BLE_SM_SET_INIT_KEY, &key_distribution, sizeof(key_distribution)));
  ESP_ERROR_CHECK(esp_ble_gap_set_security_param(
      ESP_BLE_SM_SET_RSP_KEY, &key_distribution, sizeof(key_distribution)));

  ESP_ERROR_CHECK(esp_hidd_dev_init(&hid_config, ESP_HID_TRANSPORT_BLE,
                                    hid_callback, &hid_device));
}
