#include "internal.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"

static const gpio_num_t supported_gpio[] = {
    GPIO_NUM_2,  GPIO_NUM_4,  GPIO_NUM_13, GPIO_NUM_14,
    GPIO_NUM_16, GPIO_NUM_17, GPIO_NUM_18, GPIO_NUM_19,
    GPIO_NUM_21, GPIO_NUM_22, GPIO_NUM_23, GPIO_NUM_25,
    GPIO_NUM_26, GPIO_NUM_27, GPIO_NUM_32, GPIO_NUM_33,
};

static bool parse_decimal(const char **cursor, int *value) {
  if (**cursor < '0' || **cursor > '9')
    return false;
  errno = 0;
  char *end = NULL;
  const long parsed = strtol(*cursor, &end, 10);
  if (errno != 0 || end == *cursor || parsed > INT32_MAX)
    return false;
  *cursor = end;
  *value = (int)parsed;
  return true;
}

void at_handle_gpio_command(const char *command) {
  if (command[7] != '=') {
    at_report_error("INVALID_GPIO_ARGUMENTS");
    return;
  }
  const char *cursor = command + 8;
  int pin = 0, value = 0;
  if (!parse_decimal(&cursor, &pin) || *cursor++ != ',' ||
      !parse_decimal(&cursor, &value) || *cursor != '\0') {
    at_report_error("INVALID_GPIO_ARGUMENTS");
    return;
  }
  if (value != 0 && value != 1) {
    at_report_error("GPIO_VALUE_OUT_OF_RANGE");
    return;
  }
  for (size_t i = 0; i < sizeof(supported_gpio) / sizeof(supported_gpio[0]);
       ++i) {
    if ((int)supported_gpio[i] == pin) {
      if (gpio_set_level(supported_gpio[i], value) == ESP_OK)
        at_respond_ok();
      else
        at_report_error("GPIO_WRITE_FAILED");
      return;
    }
  }
  at_report_error("GPIO_PIN_UNSUPPORTED");
}
