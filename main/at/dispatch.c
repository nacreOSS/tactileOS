#include "internal.h"

#include <ctype.h>
#include <string.h>

#include "driver/uart.h"
#include "esp_system.h"

#define UART_PORT UART_NUM_0
#define COMMAND_CAPACITY 128

static bool equals_ignore_case(const char *left, const char *right) {
  while (*left && *right) {
    if (toupper((unsigned char)*left) != toupper((unsigned char)*right))
      return false;
    ++left;
    ++right;
  }
  return *left == '\0' && *right == '\0';
}

void at_dispatch_command(const char *input) {
  char original[COMMAND_CAPACITY];
  char command[COMMAND_CAPACITY];
  const size_t length = strlen(input);
  memcpy(original, input, length + 1);
  for (size_t i = 0; i <= length; ++i)
    command[i] = (char)toupper((unsigned char)input[i]);

  at_write_text(command);
  if (equals_ignore_case(command, "AT")) {
    at_respond_ok();
  } else if (equals_ignore_case(command, "AT+GMR")) {
    at_print_module_info();
  } else if (equals_ignore_case(command, "AT+RST")) {
    at_respond_ok();
    uart_wait_tx_done(UART_PORT, pdMS_TO_TICKS(1000));
    esp_restart();
  } else if (strncmp(command, "AT+GPIO", 7) == 0) {
    at_handle_gpio_command(command);
  } else if (strncmp(command, "AT+", 3) == 0) {

    // maybe an applet registered smth. so dispatch for that.
    const char *name = command + 3;
    const char *equals = strchr(name, '=');
    const size_t name_length = equals ? (size_t)(equals - name) : strlen(name);
    const char *original_equals = strchr(original, '=');
    const char *arguments = original_equals ? original_equals + 1 : "";

    if (!at_registry_dispatch(name, name_length, arguments))
      at_report_error("UNKNOWN_COMMAND");

  } else {
    at_report_error("UNKNOWN_COMMAND");
  }
}
