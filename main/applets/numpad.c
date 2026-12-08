#include "numpad.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "bluetooth.h"
#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_event.h"
#include "esp_hid_common.h"
#include "esp_hidd.h"
#include "esp_hidd_gatts.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define TAG "numpad"
#define DEBOUNCE_SAMPLES 3
#define SCAN_PERIOD_MS 10

static const gpio_num_t row_pins[4] = {GPIO_NUM_23, GPIO_NUM_22, GPIO_NUM_21,
                                       GPIO_NUM_19};
static const gpio_num_t column_pins[4] = {GPIO_NUM_18, GPIO_NUM_17, GPIO_NUM_16,
                                          GPIO_NUM_13};

static const char keymap[4][4] = {
    {'1', '2', '3', '+'},
    {'4', '5', '6', '-'},
    {'7', '8', '9', '*'},
    {'\0', '0', '=',
     '/'}, // we use null byte as placeholder for symbol mode toggle.
};

static esp_hidd_dev_t *hid_device;
static TaskHandle_t scan_task_handle;
static bool symbol_mode;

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
    .product_id = 0x0003,
    .version = 0x0100,
    .device_name = "tactileOS Numpad",
    .manufacturer_name = "tactileOS",
    .serial_number = "tactileOS-NUMPAD-001",
    .report_maps = report_maps,
    .report_maps_len = 1,
};

static uint8_t advertising_data[] = {
    0x02, 0x01, 0x06,       // General discoverable, no BR/EDR.
    0x03, 0x03, 0x12, 0x18, // HID service.
    0x03, 0x19, 0xC1, 0x03, // Keyboard appearance.
};

static uint8_t scan_response_data[] = {
    0x11, 0x09, // Complete local name, 16 bytes.
    't',  'a',  'c', 't', 'i', 'l', 'e', 'O',
    'S',  ' ',  'N', 'u', 'm', 'p', 'a', 'd',
};

static uint8_t key_usage(char key) {
  if (key >= '1' && key <= '9')
    return (uint8_t)(0x1e + key - '1');
  if (key == '0')
    return 0x27;
  switch (key) {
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
  case '(':
    return 0x26;
  case ')':
    return 0x27;
  case '+':
    return 0x2e;
  case '-':
    return 0x2d;
  case '*':
    return 0x25;
  case '/':
    return 0x38;
  case '=':
    return 0x2e;
  case '_':
    return 0x2d;
  case '~':
    return 0x35;
  case '{':
    return 0x2f;
  case '}':
    return 0x30;
  case '|':
    return 0x31;
  default:
    return 0;
  }
}

static uint8_t key_modifier(char key) {
  switch (key) {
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
  case '+':
  case '_':
  case '~':
  case '{':
  case '}':
  case '|':
    return 0x02;
  default:
    return 0;
  }
}

static void send_key(char key) {
  if (hid_device == NULL || !tactile_bluetooth_is_authenticated() ||
      !esp_hidd_dev_connected(hid_device))
    return;

  const uint8_t usage = key_usage(key);
  if (usage == 0)
    return;
  const uint8_t report[8] = {key_modifier(key), 0, usage, 0, 0, 0, 0, 0};
  if (esp_hidd_dev_input_set(hid_device, 0, 1, (uint8_t *)report,
                             sizeof(report)) != ESP_OK)
    return;
  vTaskDelay(pdMS_TO_TICKS(30));
  const uint8_t release_report[8] = {0};
  if (esp_hidd_dev_connected(hid_device)) {
    esp_hidd_dev_input_set(hid_device, 0, 1, (uint8_t *)release_report,
                           sizeof(release_report));
  }
  vTaskDelay(pdMS_TO_TICKS(30));
}

static void send_key_at(size_t row, size_t column) {
  const char key = keymap[row][column];
  if (key != '\0') {
    char output_key = key;
    if (symbol_mode) {
      switch (key) {
      case '1':
        output_key = '!';
        break;
      case '2':
        output_key = '@';
        break;
      case '3':
        output_key = '#';
        break;
      case '4':
        output_key = '$';
        break;
      case '5':
        output_key = '%';
        break;
      case '6':
        output_key = '^';
        break;
      case '7':
        output_key = '&';
        break;
      case '8':
        output_key = '*';
        break;
      case '9':
        output_key = '(';
        break;
      case '0':
        output_key = ')';
        break;
      case '+':
        output_key = '_';
        break;
      case '-':
        output_key = '~';
        break;
      case '*':
        output_key = '{';
        break;
      case '/':
        output_key = '}';
        break;
      case '=':
        output_key = '|';
        break;
      }
    }
    send_key(output_key);
  } else {
    symbol_mode = !symbol_mode;
    const esp_err_t result = gpio_set_level(GPIO_NUM_2, symbol_mode ? 1 : 0);
    if (result != ESP_OK)
      ESP_LOGE(TAG, "Could not update symbol-mode LED: %s",
               esp_err_to_name(result));
    ESP_LOGI(TAG, "Symbol mode %s", symbol_mode ? "enabled" : "disabled");
  }
}

static esp_err_t initialize_matrix(void) {
  esp_err_t result = gpio_set_direction(GPIO_NUM_2, GPIO_MODE_OUTPUT);
  if (result != ESP_OK)
    return result;
  symbol_mode = false;
  result = gpio_set_level(GPIO_NUM_2, 0);
  if (result != ESP_OK)
    return result;

  uint64_t row_mask = 0;
  uint64_t column_mask = 0;
  for (size_t i = 0; i < 4; ++i) {
    row_mask |= 1ULL << row_pins[i];
    column_mask |= 1ULL << column_pins[i];
  }

  const gpio_config_t row_config = {
      .pin_bit_mask = row_mask,
      .mode = GPIO_MODE_OUTPUT,
      .pull_up_en = GPIO_PULLUP_DISABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type = GPIO_INTR_DISABLE,
  };
  result = gpio_config(&row_config);
  if (result != ESP_OK)
    return result;

  const gpio_config_t column_config = {
      .pin_bit_mask = column_mask,
      .mode = GPIO_MODE_INPUT,
      .pull_up_en = GPIO_PULLUP_DISABLE,
      .pull_down_en = GPIO_PULLDOWN_ENABLE,
      .intr_type = GPIO_INTR_DISABLE,
  };
  result = gpio_config(&column_config);
  if (result != ESP_OK)
    return result;

  for (size_t row = 0; row < 4; ++row) {
    result = gpio_set_level(row_pins[row], 0);
    if (result != ESP_OK)
      return result;
  }
  return ESP_OK;
}

static void scan_task(void *argument) {
  (void)argument;
  bool previous[4][4] = {{false}};
  uint8_t pressed_samples[4][4] = {{0}};
  uint8_t released_samples[4][4] = {{0}};

  for (;;) {
    for (size_t row = 0; row < 4; ++row) {
      gpio_set_level(row_pins[row], 1);

      esp_rom_delay_us(50);
      for (size_t column = 0; column < 4; ++column) {
        const bool pressed = gpio_get_level(column_pins[column]) != 0;
        if (pressed) {
          released_samples[row][column] = 0;
          if (pressed_samples[row][column] < DEBOUNCE_SAMPLES)
            ++pressed_samples[row][column];
          if (!previous[row][column] &&
              pressed_samples[row][column] >= DEBOUNCE_SAMPLES) {
            previous[row][column] = true;
            send_key_at(row, column);
          }
        } else {
          pressed_samples[row][column] = 0;
          if (released_samples[row][column] < DEBOUNCE_SAMPLES)
            ++released_samples[row][column];
          if (released_samples[row][column] >= DEBOUNCE_SAMPLES)
            previous[row][column] = false;
        }
      }
      gpio_set_level(row_pins[row], 0);
    }
    vTaskDelay(pdMS_TO_TICKS(SCAN_PERIOD_MS));
  }
}

static void bluetooth_event_callback(tactile_bluetooth_event_t event) {
  if (event == TACTILE_BLUETOOTH_CONNECTED)
    ESP_LOGI(TAG, "BLE host connected");
  else if (event == TACTILE_BLUETOOTH_DISCONNECTED)
    ESP_LOGI(TAG, "BLE host disconnected");
  else if (event == TACTILE_BLUETOOTH_AUTHENTICATED)
    ESP_LOGI(TAG, "BLE host authenticated");
  else if (event == TACTILE_BLUETOOTH_AUTHENTICATION_FAILED)
    ESP_LOGE(TAG, "BLE host authentication failed");
}

static void hid_callback(void *handler_args, esp_event_base_t base, int32_t id,
                         void *event_data) {
  (void)handler_args;
  (void)base;
  (void)event_data;
  if ((esp_hidd_event_t)id != ESP_HIDD_START_EVENT)
    return;

  ESP_LOGI(TAG, "BLE HID profile ready");
  const esp_err_t result = tactile_bluetooth_advertise(
      "tactileOS Numpad", advertising_data, sizeof(advertising_data),
      scan_response_data, sizeof(scan_response_data), bluetooth_event_callback);
  if (result != ESP_OK) {
    ESP_LOGE(TAG, "Could not start BLE advertising: %s",
             esp_err_to_name(result));
    return;
  }

  if (scan_task_handle == NULL &&
      xTaskCreate(scan_task, "numpad_scan", 3072, NULL, 5, &scan_task_handle) !=
          pdPASS) {
    scan_task_handle = NULL;
    ESP_LOGE(TAG, "Could not create numpad scan task");
  }
}

static esp_err_t numpad_start(void) {
  esp_err_t result = initialize_matrix();
  if (result != ESP_OK)
    return result;
  result =
      tactile_bluetooth_register_gatts_handler(esp_hidd_gatts_event_handler);
  if (result != ESP_OK)
    return result;
  return esp_hidd_dev_init(&hid_config, ESP_HID_TRANSPORT_BLE, hid_callback,
                           &hid_device);
}

const tactile_applet_t numpad_applet = {
    .name = "numpad",
    .start = numpad_start,
};
