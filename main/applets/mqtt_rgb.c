#include "mqtt_rgb.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_err.h"
#include "esp_log.h"
#include "mqtt.h"

#define TAG "mqtt_rgb"
#define COLOR_PREFIX "color: #"
#define COLOR_PAYLOAD_LENGTH 14

enum {
  RGB_RED_CHANNEL = LEDC_CHANNEL_0,
  RGB_GREEN_CHANNEL = LEDC_CHANNEL_1,
  RGB_BLUE_CHANNEL = LEDC_CHANNEL_2,
};

static bool parse_hex_byte(const char *text, uint8_t *value) {
  uint8_t parsed = 0;
  for (size_t i = 0; i < 2; ++i) {
    const unsigned char digit = (unsigned char)text[i];
    uint8_t nibble;
    if (digit >= '0' && digit <= '9')
      nibble = (uint8_t)(digit - '0');
    else if (digit >= 'a' && digit <= 'f')
      nibble = (uint8_t)(digit - 'a' + 10);
    else if (digit >= 'A' && digit <= 'F')
      nibble = (uint8_t)(digit - 'A' + 10);
    else
      return false;
    parsed = (uint8_t)((parsed << 4) | nibble);
  }
  *value = parsed;
  return true;
}

static void mqtt_rgb_message(const char *topic, size_t topic_length,
                             const char *payload, size_t payload_length,
                             size_t offset, size_t total_length,
                             void *context) {
  (void)topic;
  (void)topic_length;
  (void)context;

  if (payload == NULL || offset != 0 || payload_length != total_length ||
      payload_length != COLOR_PAYLOAD_LENGTH ||
      memcmp(payload, COLOR_PREFIX, sizeof(COLOR_PREFIX) - 1) != 0)
    return;

  uint8_t red, green, blue;
  if (!parse_hex_byte(payload + 8, &red) ||
      !parse_hex_byte(payload + 10, &green) ||
      !parse_hex_byte(payload + 12, &blue))
    return;

  const uint32_t duties[] = {red, green, blue};
  const ledc_channel_t channels[] = {RGB_RED_CHANNEL, RGB_GREEN_CHANNEL,
                                     RGB_BLUE_CHANNEL};
  for (size_t i = 0; i < 3; ++i) {
    esp_err_t result = ledc_set_duty(LEDC_LOW_SPEED_MODE, channels[i], duties[i]);
    if (result == ESP_OK)
      result = ledc_update_duty(LEDC_LOW_SPEED_MODE, channels[i]);
    if (result != ESP_OK) {
      ESP_LOGW(TAG, "Could not update RGB PWM: %s", esp_err_to_name(result));
      return;
    }
  }
}

static esp_err_t configure_channel(ledc_channel_t channel, gpio_num_t gpio) {
  const ledc_channel_config_t config = {
      .gpio_num = gpio,
      .speed_mode = LEDC_LOW_SPEED_MODE,
      .channel = channel,
      .intr_type = LEDC_INTR_DISABLE,
      .timer_sel = LEDC_TIMER_0,
      .duty = 0,
      .hpoint = 0,
      .flags.output_invert = 0,
  };
  return ledc_channel_config(&config);
}

static esp_err_t mqtt_rgb_start(void) {
  const ledc_timer_config_t timer = {
      .speed_mode = LEDC_LOW_SPEED_MODE,
      .duty_resolution = LEDC_TIMER_8_BIT,
      .timer_num = LEDC_TIMER_0,
      .freq_hz = 5000,
      .clk_cfg = LEDC_AUTO_CLK,
  };
  esp_err_t result = ledc_timer_config(&timer);
  if (result != ESP_OK)
    return result;

  result = configure_channel(RGB_RED_CHANNEL, GPIO_NUM_27);
  if (result == ESP_OK)
    result = configure_channel(RGB_GREEN_CHANNEL, GPIO_NUM_26);
  if (result == ESP_OK)
    result = configure_channel(RGB_BLUE_CHANNEL, GPIO_NUM_25);
  if (result != ESP_OK)
    return result;

  tactile_mqtt_set_message_handler(mqtt_rgb_message, NULL);
  return ESP_OK;
}

const tactile_applet_t mqtt_rgb_applet = {
    .name = "mqtt_rgb",
    .start = mqtt_rgb_start,
};
