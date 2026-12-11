#include "applet.h"
#include "at.h"
#include "bluetooth.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_system.h"
#include "network/http.h"
#include "network/mqtt.h"
#include "network/wifi.h"

#define TAG "tactileOS"

static const gpio_num_t output_pins[] = {
    GPIO_NUM_2,  GPIO_NUM_4,  GPIO_NUM_13, GPIO_NUM_14,
    GPIO_NUM_16, GPIO_NUM_17, GPIO_NUM_18, GPIO_NUM_19,
    GPIO_NUM_21, GPIO_NUM_22, GPIO_NUM_23, GPIO_NUM_25,
    GPIO_NUM_26, GPIO_NUM_27, GPIO_NUM_32, GPIO_NUM_33,
};

static void init_uart(void) {
  const uart_config_t config = {
      .baud_rate = 115200,
      .data_bits = UART_DATA_8_BITS,
      .parity = UART_PARITY_DISABLE,
      .stop_bits = UART_STOP_BITS_1,
      .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
      .source_clk = UART_SCLK_DEFAULT,
  };

  ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 1024, 0, 0, NULL, 0));
  ESP_ERROR_CHECK(uart_param_config(UART_NUM_0, &config));
  ESP_ERROR_CHECK(uart_set_pin(UART_NUM_0, GPIO_NUM_1, GPIO_NUM_3,
                               UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
}

static void init_gpio_outputs(void) {
  uint64_t pin_mask = 0;
  for (size_t i = 0; i < sizeof(output_pins) / sizeof(output_pins[0]); ++i) {
    pin_mask |= 1ULL << output_pins[i];
  }

  const gpio_config_t config = {
      .pin_bit_mask = pin_mask,
      .mode = GPIO_MODE_OUTPUT,
      .pull_up_en = GPIO_PULLUP_DISABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE,
      .intr_type = GPIO_INTR_DISABLE,
  };
  ESP_ERROR_CHECK(gpio_config(&config));
}

void app_main(void) {
  // UART0 is also the AT command port, so keep ESP-IDF log output off that
  // port.
  esp_log_level_set("*", ESP_LOG_INFO);

  init_gpio_outputs();
  init_uart();
  at_init();
  esp_err_t result = tactile_bluetooth_init();
  if (result == ESP_OK) {
    const esp_err_t wifi_result = tactile_wifi_init();
    if (wifi_result != ESP_OK) {
      ESP_LOGE(TAG, "Wi-Fi initialization failed: %s",
               esp_err_to_name(wifi_result));
    }
    const esp_err_t http_result = tactile_http_init();
    if (http_result != ESP_OK) {
      ESP_LOGE(TAG, "HTTP initialization failed: %s",
               esp_err_to_name(http_result));
    }
    const esp_err_t mqtt_result = tactile_mqtt_init();
    if (mqtt_result != ESP_OK) {
      ESP_LOGE(TAG, "MQTT initialization failed: %s",
               esp_err_to_name(mqtt_result));
    }
    result = tactile_applets_start();
  }
  if (result != ESP_OK) {
    ESP_LOGE(TAG, "Runtime startup failed: %s", esp_err_to_name(result));
  }

  uint8_t byte;
  for (;;) {
    const int count = uart_read_bytes(UART_NUM_0, &byte, 1, portMAX_DELAY);
    if (count == 1) {
      at_receive_byte(byte);
    }
  }
}
