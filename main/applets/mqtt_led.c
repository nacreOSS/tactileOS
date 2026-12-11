#include "mqtt_led.h"

#include <stdbool.h>
#include <string.h>

#include "at.h"
#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"
#include "mqtt.h"

#define TAG "mqtt_led"
#define LED_GPIO GPIO_NUM_2

static void mqtt_led_message(const char *topic, size_t topic_length,
                             const char *payload, size_t payload_length,
                             size_t offset, size_t total_length,
                             void *context) {
  (void)topic;
  (void)topic_length;
  (void)context;

  // These short commands should arrive in one MQTT data event. Ignore
  // fragmented or malformed messages rather than acting on partial input.
  if (payload == NULL || offset != 0 || payload_length != total_length)
    return;

  bool turn_on;
  if (payload_length == 5 && memcmp(payload, "ledon", 5) == 0)
    turn_on = true;
  else if (payload_length == 6 && memcmp(payload, "ledoff", 6) == 0)
    turn_on = false;
  else
    return;

  const esp_err_t result = gpio_set_level(LED_GPIO, turn_on ? 1 : 0);
  if (result != ESP_OK) {
    ESP_LOGW(TAG, "Could not set LED GPIO: %s", esp_err_to_name(result));
    return;
  }

  at_write_unsolicited(turn_on ? "\r\n+MQTTLED:ON\r\n"
                               : "\r\n+MQTTLED:OFF\r\n");
}

static esp_err_t mqtt_led_start(void) {
  esp_err_t result = gpio_set_direction(LED_GPIO, GPIO_MODE_OUTPUT);
  if (result != ESP_OK)
    return result;

  result = gpio_set_level(LED_GPIO, 0);
  if (result != ESP_OK)
    return result;

  tactile_mqtt_set_message_handler(mqtt_led_message, NULL);
  return ESP_OK;
}

const tactile_applet_t mqtt_led_applet = {
    .name = "mqtt_led",
    .start = mqtt_led_start,
};
