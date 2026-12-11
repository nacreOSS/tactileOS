#include "led_blinker.h"

#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "at.h"
#include "driver/gpio.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define LED_GPIO GPIO_NUM_2
#define LED_TASK_STACK_SIZE 2048
#define LED_TASK_PRIORITY 5

static volatile bool led_on;
static volatile bool led_enabled;
static volatile uint32_t led_delay_ms;
static TaskHandle_t led_task_handle = NULL;

static esp_err_t set_led(bool on) {
  const esp_err_t result = gpio_set_level(LED_GPIO, on ? 1 : 0);
  if (result != ESP_OK)
    return result;
  led_on = on;
  return ESP_OK;
}

static void wake_led_task(void) {
  if (led_task_handle != NULL)
    xTaskNotifyGive(led_task_handle);
}

static void handle_led_command(const char *arguments) {
  if (strcmp(arguments, "?") == 0) {
    at_write_unsolicited(led_enabled ? "\r\n+LED:1\r\n" : "\r\n+LED:0\r\n");
    at_respond_ok();
    return;
  }

  if (arguments[0] == '0' && arguments[1] == '\0')
    led_enabled = false;
  else if (arguments[0] == '1' && arguments[1] == '\0')
    led_enabled = true;
  else {
    at_respond_error("INVALID_LED_ARGUMENT");
    return;
  }

  wake_led_task();
  at_respond_ok();
}

static void handle_led_delay_command(const char *arguments) {
  if (strcmp(arguments, "?") == 0) {
    char response[48];
    snprintf(response, sizeof(response), "\r\n+LEDDELAY:%lu\r\n",
             (unsigned long)led_delay_ms);
    at_write_unsolicited(response);
    at_respond_ok();
    return;
  }

  if (arguments[0] == '\0') {
    at_respond_error("INVALID_LED_DELAY");
    return;
  }

  for (const char *character = arguments; *character != '\0'; ++character) {
    if (*character < '0' || *character > '9') {
      at_respond_error("INVALID_LED_DELAY");
      return;
    }
  }

  char *end = NULL;
  errno = 0;
  const unsigned long delay_ms = strtoul(arguments, &end, 10);
  if (errno == ERANGE || end == arguments || *end != '\0' ||
      delay_ms > UINT32_MAX) {
    at_respond_error("INVALID_LED_DELAY");
    return;
  }

  led_delay_ms = (uint32_t)delay_ms;
  wake_led_task();
  at_respond_ok();
}

static void led_blink_task(void *argument) {
  (void)argument;

  for (;;) {
    const bool enabled = led_enabled;
    const uint32_t delay_ms = led_delay_ms;

    if (!enabled || delay_ms == 0) {
      (void)set_led(enabled); // disabled = off; enabled with zero delay = on
      ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
      continue;
    }

    TickType_t ticks = pdMS_TO_TICKS(delay_ms);
    if (ticks == 0)
      ticks = 1;

    // A notification means settings changed; timeout means blink now.
    if (ulTaskNotifyTake(pdTRUE, ticks) == 0 && led_enabled &&
        led_delay_ms == delay_ms) {
      (void)set_led(!led_on);
    }
  }
}

static esp_err_t led_blinker_start(void) {
  esp_err_t result = at_register_command("LED", handle_led_command);
  if (result != ESP_OK)
    return result;

  result = at_register_command("LEDDELAY", handle_led_delay_command);
  if (result != ESP_OK)
    return result;

  result = gpio_set_direction(LED_GPIO, GPIO_MODE_OUTPUT);
  if (result != ESP_OK)
    return result;

  result = set_led(false);
  if (result != ESP_OK)
    return result;

  if (xTaskCreate(led_blink_task, "led_blink", LED_TASK_STACK_SIZE, NULL,
                  LED_TASK_PRIORITY, &led_task_handle) != pdPASS)
    return ESP_ERR_NO_MEM;

  return ESP_OK;
}

const tactile_applet_t led_blinker_applet = {
    .name = "led_blinker",
    .start = led_blinker_start,
};
