#include "hello_keyboard.h"

#include <errno.h>
#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "at.h"
#include "bluetooth.h"
#include "esp_err.h"
#include "esp_event.h"
#include "esp_hid_common.h"
#include "esp_hidd.h"
#include "esp_hidd_gatts.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define TAG "hello_keyboard"

static esp_hidd_dev_t *hid_device;
static TaskHandle_t keyboard_task_handle;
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
    0x02, 0x01, 0x06,       // General discoverable, no BR/EDR.
    0x03, 0x03, 0x12, 0x18, // Complete 16-bit UUID list: HID service.
    0x03, 0x19, 0xC1, 0x03, // Appearance: keyboard.
};

static uint8_t scan_response_data[] = {
    0x13, 0x09, // Complete local name, 18 bytes.
    't',  'a',  'c', 't', 'i', 'l', 'e', 'O', 'S',
    ' ',  'K',  'e', 'y', 'b', 'o', 'a', 'r', 'd',
};

static void bluetooth_event_callback(tactile_bluetooth_event_t event) {
  switch (event) {
  case TACTILE_BLUETOOTH_CONNECTED:
    ESP_LOGI(TAG, "BLE host connected");
    break;
  case TACTILE_BLUETOOTH_DISCONNECTED:
    ESP_LOGI(TAG, "BLE host disconnected");
    if (keyboard_task_handle != NULL) {
      vTaskDelete(keyboard_task_handle);
      keyboard_task_handle = NULL;
    }
    break;
  case TACTILE_BLUETOOTH_AUTHENTICATED:
    ESP_LOGI(TAG, "BLE host authenticated");
    break;
  case TACTILE_BLUETOOTH_AUTHENTICATION_FAILED:
    ESP_LOGE(TAG, "BLE host authentication failed");
    break;
  }
}

static uint8_t key_modifier(char ch) {
  if (ch >= 'A' && ch <= 'Z')
    return 0x02;
  switch (ch) {
  case '!':
  case '@':
  case '#':
  case '$':
  case '%':
  case '^':
  case '&':
  case '*':
  case '(':
  case ')':
  case '_':
  case '+':
  case '{':
  case '}':
  case '|':
  case ':':
  case '"':
  case '~':
  case '<':
  case '>':
  case '?':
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
  case '!':
    return 0x1e;
  case '@':
    return 0x1f;
  case '#':
    return 0x20;
  case '$':
    return 0x21;
  case '%':
    return 0x22;
  case '^':
    return 0x23;
  case '&':
    return 0x24;
  case '*':
    return 0x25;
  case '(':
    return 0x26;
  case ')':
    return 0x27;
  case '-':
  case '_':
    return 0x2d;
  case '=':
  case '+':
    return 0x2e;
  case '[':
  case '{':
    return 0x2f;
  case ']':
  case '}':
    return 0x30;
  case '\\':
  case '|':
    return 0x31;
  case ';':
  case ':':
    return 0x33;
  case '\'':
  case '"':
    return 0x34;
  case '`':
  case '~':
    return 0x35;
  case ',':
  case '<':
    return 0x36;
  case '.':
  case '>':
    return 0x37;
  case '/':
  case '?':
    return 0x38;
  default:
    return 0;
  }
}

static void send_character(char ch) {
  if (!tactile_bluetooth_is_authenticated() ||
      !esp_hidd_dev_connected(hid_device))
    return;
  const uint8_t usage = key_usage(ch);
  if (usage == 0 && ch != '\0') {
    ESP_LOGW(TAG, "Skipping unsupported character 0x%02x", (unsigned char)ch);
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
    if (!tactile_bluetooth_is_authenticated() ||
        !esp_hidd_dev_connected(hid_device))
      break;
    send_character(text[i]);
  }
  keyboard_task_handle = NULL;
  vTaskDelete(NULL);
}

hello_keyboard_type_result_t hello_keyboard_schedule_type(uint32_t delay_ms,
                                                          const char *text) {
  if (!tactile_bluetooth_is_authenticated() ||
      !esp_hidd_dev_connected(hid_device))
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

static void handle_type_command(const char *arguments) {
  const char *cursor = arguments;
  if (*cursor < '0' || *cursor > '9') {
    at_respond_error("INVALID_TYPE_ARGUMENTS");
    return;
  }

  errno = 0;
  char *end = NULL;
  const unsigned long delay_ms = strtoul(cursor, &end, 10);
  if (errno != 0 || end == cursor || delay_ms > UINT32_MAX ||
      (*end != '\0' && *end != ',')) {
    at_respond_error("INVALID_TYPE_ARGUMENTS");
    return;
  }

  const char *text = *end == ',' ? end + 1 : NULL;
  switch (hello_keyboard_schedule_type((uint32_t)delay_ms, text)) {
  case HELLO_KEYBOARD_TYPE_OK:
    at_respond_ok();
    break;
  case HELLO_KEYBOARD_TYPE_NOT_AUTHENTICATED:
    at_respond_error("BLE_NOT_AUTHENTICATED");
    break;
  case HELLO_KEYBOARD_TYPE_BUSY:
    at_respond_error("TYPE_ALREADY_PENDING");
    break;
  case HELLO_KEYBOARD_TYPE_TASK_FAILED:
    at_respond_error("TYPE_TEXT_TOO_LONG_OR_TASK_FAILED");
    break;
  }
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
    {
      const esp_err_t result = tactile_bluetooth_advertise(
          "tactileOS Keyboard", advertising_data, sizeof(advertising_data),
          scan_response_data, sizeof(scan_response_data),
          bluetooth_event_callback);
      if (result != ESP_OK) {
        ESP_LOGE(TAG, "Could not start BLE advertising: %s",
                 esp_err_to_name(result));
      }
    }
    break;
  case ESP_HIDD_STOP_EVENT:
    ESP_LOGI(TAG, "BLE HID stopped");
    break;
  default:
    (void)data;
    break;
  }
}

static esp_err_t hello_keyboard_start(void) {
  esp_err_t result = at_register_command("TYPE", handle_type_command);
  if (result != ESP_OK)
    return result;
  result =
      tactile_bluetooth_register_gatts_handler(esp_hidd_gatts_event_handler);
  if (result != ESP_OK)
    return result;

  return esp_hidd_dev_init(&hid_config, ESP_HID_TRANSPORT_BLE, hid_callback,
                           &hid_device);
}

const tactile_applet_t hello_keyboard_applet = {
    .name = "hello_keyboard",
    .start = hello_keyboard_start,
};
