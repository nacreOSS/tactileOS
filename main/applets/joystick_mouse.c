#include "joystick_mouse.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "at.h"
#include "bluetooth.h"
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_err.h"
#include "esp_event.h"
#include "esp_hid_common.h"
#include "esp_hidd.h"
#include "esp_hidd_gatts.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define TAG "joystick_mouse"
#define JOYSTICK_X_CHANNEL ADC_CHANNEL_6 // GPIO34, ADC1
#define JOYSTICK_Y_CHANNEL ADC_CHANNEL_7 // GPIO35, ADC1
#define JOYSTICK_BUTTON_GPIO GPIO_NUM_39
#define JOYSTICK_CENTER 2048
#define JOYSTICK_DEADZONE 450
#define JOYSTICK_MAX_STEP 8

static esp_hidd_dev_t *hid_device;
static adc_oneshot_unit_handle_t adc_handle;
static TaskHandle_t mouse_task_handle;
static volatile bool mouse_enabled = true;
static volatile bool mouse_log_enabled = true;

static const uint8_t mouse_report_map[] = {
    0x05, 0x01, // Usage Page (Generic Desktop)
    0x09, 0x02, // Usage (Mouse)
    0xA1, 0x01, // Collection (Application)
    0x85, 0x01, //   Report ID (1)
    0x09, 0x01, //   Usage (Pointer)
    0xA1, 0x00, //   Collection (Physical)
    0x05, 0x09, //     Usage Page (Buttons)
    0x19, 0x01, //     Usage Minimum (Button 1)
    0x29, 0x03, //     Usage Maximum (Button 3)
    0x15, 0x00, //     Logical Minimum (0)
    0x25, 0x01, //     Logical Maximum (1)
    0x95, 0x03, //     Report Count (3)
    0x75, 0x01, //     Report Size (1)
    0x81, 0x02, //     Input (Data, Variable, Absolute)
    0x95, 0x01, //     Report Count (1)
    0x75, 0x05, //     Report Size (5)
    0x81, 0x03, //     Input (Constant)
    0x05, 0x01, //     Usage Page (Generic Desktop)
    0x09, 0x30, //     Usage (X)
    0x09, 0x31, //     Usage (Y)
    0x09, 0x38, //     Usage (Wheel)
    0x15, 0x81, //     Logical Minimum (-127)
    0x25, 0x7F, //     Logical Maximum (127)
    0x75, 0x08, //     Report Size (8)
    0x95, 0x03, //     Report Count (3)
    0x81, 0x06, //     Input (Data, Variable, Relative)
    0xC0,       //   End Collection
    0xC0,       // End Collection
};

static esp_hid_raw_report_map_t report_maps[] = {
    {.data = mouse_report_map, .len = sizeof(mouse_report_map)},
};

static const esp_hid_device_config_t hid_config = {
    .vendor_id = 0x303A,
    .product_id = 0x0002,
    .version = 0x0100,
    .device_name = "tactileOS Mouse",
    .manufacturer_name = "tactileOS",
    .serial_number = "tactileOS-MOUSE-001",
    .report_maps = report_maps,
    .report_maps_len = 1,
};

static uint8_t advertising_data[] = {
    0x02, 0x01, 0x06,       // General discoverable, no BR/EDR.
    0x03, 0x03, 0x12, 0x18, // HID service UUID 0x1812.
    0x03, 0x19, 0xC2, 0x03, // Mouse appearance.
};

static uint8_t scan_response_data[] = {
    0x10, 0x09, // Complete local name, 15 bytes.
    't',  'a',  'c', 't', 'i', 'l', 'e', 'O', 'S', ' ', 'M', 'o', 'u', 's', 'e',
};

static esp_err_t initialize_joystick(void) {
  const adc_oneshot_unit_init_cfg_t unit_config = {
      .unit_id = ADC_UNIT_1,
      .ulp_mode = ADC_ULP_MODE_DISABLE,
  };
  esp_err_t result = adc_oneshot_new_unit(&unit_config, &adc_handle);
  if (result != ESP_OK)
    return result;

  const adc_oneshot_chan_cfg_t channel_config = {
      .atten = ADC_ATTEN_DB_12,
      .bitwidth = ADC_BITWIDTH_12,
  };
  result = adc_oneshot_config_channel(adc_handle, JOYSTICK_X_CHANNEL,
                                      &channel_config);
  if (result != ESP_OK)
    return result;
  result = adc_oneshot_config_channel(adc_handle, JOYSTICK_Y_CHANNEL,
                                      &channel_config);
  if (result != ESP_OK)
    return result;

  const gpio_config_t button_config = {
      .pin_bit_mask = 1ULL << JOYSTICK_BUTTON_GPIO,
      .mode = GPIO_MODE_INPUT,
      .pull_up_en = GPIO_PULLUP_DISABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type = GPIO_INTR_DISABLE,
  };
  return gpio_config(&button_config);
}

static int8_t axis_to_step(int raw_value) {
  const int offset = raw_value - JOYSTICK_CENTER;
  const int magnitude = abs(offset);
  if (magnitude <= JOYSTICK_DEADZONE)
    return 0;

  int step = (magnitude - JOYSTICK_DEADZONE) * JOYSTICK_MAX_STEP /
             (JOYSTICK_CENTER - JOYSTICK_DEADZONE);
  if (step < 1)
    step = 1;
  if (step > JOYSTICK_MAX_STEP)
    step = JOYSTICK_MAX_STEP;
  return (int8_t)(offset < 0 ? -step : step);
}

static void send_mouse_report(bool left_button, int8_t x, int8_t y) {
  if (hid_device == NULL || !tactile_bluetooth_is_connected() ||
      !tactile_bluetooth_is_authenticated())
    return;

  const uint8_t report[4] = {
      left_button ? 0x01 : 0x00,
      (uint8_t)x,
      (uint8_t)y,
      0,
  };
  esp_hidd_dev_input_set(hid_device, 0, 1, (uint8_t *)report, sizeof(report));
}

static void mouse_task(void *argument) {
  (void)argument;
  int previous_x = -1;
  int previous_y = -1;
  for (;;) {
    int raw_x = JOYSTICK_CENTER;
    int raw_y = JOYSTICK_CENTER;
    const esp_err_t x_result =
        adc_oneshot_read(adc_handle, JOYSTICK_X_CHANNEL, &raw_x);
    const esp_err_t y_result =
        adc_oneshot_read(adc_handle, JOYSTICK_Y_CHANNEL, &raw_y);
    if (x_result == ESP_OK && y_result == ESP_OK) {
      if (mouse_log_enabled && (raw_x != previous_x || raw_y != previous_y)) {
        char position[32];
        const int length =
            snprintf(position, sizeof(position), "(%d, %d)\r\n", raw_x, raw_y);
        if (length > 0 && (size_t)length < sizeof(position))
          at_write_unsolicited(position);
      }
      previous_x = raw_x;
      previous_y = raw_y;

      if (mouse_enabled && tactile_bluetooth_is_authenticated()) {
        const bool left_button = gpio_get_level(JOYSTICK_BUTTON_GPIO) == 0;
        send_mouse_report(left_button, axis_to_step(raw_x),
                          (int8_t)-axis_to_step(raw_y));
      }
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}

static void handle_mouse_command(const char *arguments) {
  if (strcmp(arguments, "?") == 0) {
    at_write_unsolicited(mouse_enabled ? "\r\n+MOUSE:1\r\n"
                                       : "\r\n+MOUSE:0\r\n");
    at_respond_ok();
  } else if (strcmp(arguments, "0") == 0) {
    mouse_enabled = false;
    send_mouse_report(false, 0, 0);
    at_respond_ok();
  } else if (strcmp(arguments, "1") == 0) {
    mouse_enabled = true;
    at_respond_ok();
  } else {
    at_respond_error("INVALID_MOUSE_ARGUMENT");
  }
}

static void handle_mouse_log_command(const char *arguments) {
  if (strcmp(arguments, "?") == 0) {
    at_write_unsolicited(mouse_log_enabled ? "\r\n+MOUSELOG:1\r\n"
                                           : "\r\n+MOUSELOG:0\r\n");
    at_respond_ok();
  } else if (strcmp(arguments, "0") == 0) {
    mouse_log_enabled = false;
    at_respond_ok();
  } else if (strcmp(arguments, "1") == 0) {
    mouse_log_enabled = true;
    at_respond_ok();
  } else {
    at_respond_error("INVALID_MOUSELOG_ARGUMENT");
  }
}

static void hid_callback(void *handler_args, esp_event_base_t base, int32_t id,
                         void *event_data) {
  (void)handler_args;
  (void)base;
  const esp_hidd_event_t event = (esp_hidd_event_t)id;
  esp_hidd_event_data_t *data = event_data;

  switch (event) {
  case ESP_HIDD_START_EVENT: {
    const esp_err_t result = tactile_bluetooth_advertise(
        "tactileOS Mouse", advertising_data, sizeof(advertising_data),
        scan_response_data, sizeof(scan_response_data), NULL);
    if (result != ESP_OK) {
      ESP_LOGE(TAG, "Could not start BLE advertising: %s",
               esp_err_to_name(result));
      break;
    }
    if (mouse_task_handle == NULL &&
        xTaskCreate(mouse_task, "joystick_mouse", 3072, NULL, 5,
                    &mouse_task_handle) != pdPASS) {
      mouse_task_handle = NULL;
      ESP_LOGE(TAG, "Could not create joystick mouse task");
    }
    break;
  }
  default:
    (void)data;
    break;
  }
}

static esp_err_t joystick_mouse_start(void) {
  esp_err_t result = at_register_command("MOUSE", handle_mouse_command);
  if (result != ESP_OK)
    return result;
  result = at_register_command("MOUSELOG", handle_mouse_log_command);
  if (result != ESP_OK)
    return result;
  result = initialize_joystick();
  if (result != ESP_OK)
    return result;
  result =
      tactile_bluetooth_register_gatts_handler(esp_hidd_gatts_event_handler);
  if (result != ESP_OK)
    return result;

  return esp_hidd_dev_init(&hid_config, ESP_HID_TRANSPORT_BLE, hid_callback,
                           &hid_device);
}

const tactile_applet_t joystick_mouse_applet = {
    .name = "joystick_mouse",
    .start = joystick_mouse_start,
};
