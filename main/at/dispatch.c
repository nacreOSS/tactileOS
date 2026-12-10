#include "internal.h"

#include <ctype.h>
#include <stdint.h>
#include <string.h>

#include "driver/uart.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_system.h"
#include "nvs.h"

#define UART_PORT UART_NUM_0
#define COMMAND_CAPACITY 128
#define ECHO_NVS_NAMESPACE "at"
#define ECHO_NVS_KEY "echo"
#define TAG "tactile_at"

static bool echo_enabled = true;
static bool echo_preference_loaded;
static bool echo_preference_saved;

static void load_echo_preference(void) {
  if (echo_preference_loaded)
    return;
  echo_preference_loaded = true;

  nvs_handle_t handle;
  esp_err_t result = nvs_open(ECHO_NVS_NAMESPACE, NVS_READONLY, &handle);
  if (result == ESP_ERR_NVS_NOT_FOUND)
    return;
  if (result != ESP_OK) {
    ESP_LOGW(TAG, "Could not read echo preference: %s",
             esp_err_to_name(result));
    return;
  }

  uint8_t stored_value;
  result = nvs_get_u8(handle, ECHO_NVS_KEY, &stored_value);
  nvs_close(handle);
  if (result == ESP_ERR_NVS_NOT_FOUND)
    return;
  if (result != ESP_OK) {
    ESP_LOGW(TAG, "Could not read valid echo preference: %s",
             esp_err_to_name(result));
    return;
  }
  if (stored_value > 1) {
    ESP_LOGW(TAG, "Ignoring invalid stored echo preference: %u",
             (unsigned)stored_value);
    return;
  }
  echo_enabled = stored_value != 0;
  echo_preference_saved = true;
}

static esp_err_t save_echo_preference(bool enabled) {
  if (echo_preference_saved && echo_enabled == enabled)
    return ESP_OK;

  nvs_handle_t handle;
  esp_err_t result = nvs_open(ECHO_NVS_NAMESPACE, NVS_READWRITE, &handle);
  if (result != ESP_OK)
    return result;
  result = nvs_set_u8(handle, ECHO_NVS_KEY, enabled ? 1 : 0);
  if (result == ESP_OK)
    result = nvs_commit(handle);
  nvs_close(handle);
  if (result == ESP_OK)
    echo_preference_saved = true;
  return result;
}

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
  load_echo_preference();

  char command[COMMAND_CAPACITY];
  const size_t length = strlen(input);
  const char *input_equals = strchr(input, '=');
  const bool query = input_equals == NULL && length > 0 &&
                     input[length - 1] == '?';
  const size_t command_name_length =
      input_equals != NULL ? (size_t)(input_equals - input)
                           : (query ? length - 1 : length);
  for (size_t i = 0; i < command_name_length; ++i)
    command[i] = (char)toupper((unsigned char)input[i]);
  memcpy(command + command_name_length, input + command_name_length,
         length - command_name_length + 1);

  if (echo_enabled) {
    const size_t echo_length =
        input_equals != NULL ? (size_t)(input_equals - input) + 1 : length;
    char echo[COMMAND_CAPACITY];
    memcpy(echo, input, echo_length);
    echo[echo_length] = '\0';
    at_write_text(echo);
  }

  if (equals_ignore_case(command, "AT")) {
    at_respond_ok();
  } else if (equals_ignore_case(command, "AT+ECHO?")) {
    at_write_text(echo_enabled ? "\r\n+ECHO:1\r\n" : "\r\n+ECHO:0\r\n");
    at_respond_ok();
  } else if (strncmp(command, "AT+ECHO=", 8) == 0) {
    bool requested_value;
    if (strcmp(input + 8, "0") == 0)
      requested_value = false;
    else if (strcmp(input + 8, "1") == 0)
      requested_value = true;
    else {
      at_respond_error("INVALID_ECHO_ARGUMENT");
      return;
    }
    const esp_err_t result = save_echo_preference(requested_value);
    if (result != ESP_OK) {
      ESP_LOGW(TAG, "Could not save echo preference: %s",
               esp_err_to_name(result));
      at_respond_error("ECHO_SAVE_FAILED");
      return;
    }
    echo_enabled = requested_value;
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
    const size_t name_length = command_name_length - 3;
    const char *arguments = query ? "?"
                                  : (input_equals != NULL ? input_equals + 1
                                                          : "");

    if (!at_registry_dispatch(name, name_length, arguments))
      at_report_error("UNKNOWN_COMMAND");

  } else {
    at_report_error("UNKNOWN_COMMAND");
  }
}
