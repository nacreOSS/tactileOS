#include "at.h"
#include "applets/hello_keyboard.h"

#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_chip_info.h"
#include "esp_err.h"
#include "esp_flash.h"
#include "esp_mac.h"
#include "esp_system.h"

#define UART_PORT UART_NUM_0
#define LINE_CAPACITY 128

static const gpio_num_t supported_gpio[] = {
    GPIO_NUM_2,  GPIO_NUM_4,  GPIO_NUM_13, GPIO_NUM_14,
    GPIO_NUM_16, GPIO_NUM_17, GPIO_NUM_18, GPIO_NUM_19,
    GPIO_NUM_21, GPIO_NUM_22, GPIO_NUM_23, GPIO_NUM_25,
    GPIO_NUM_26, GPIO_NUM_27, GPIO_NUM_32, GPIO_NUM_33,
};

static char line[LINE_CAPACITY];
static size_t line_length;
static bool discard_until_end;
static bool previous_was_cr;

static void write_text(const char *text) {
  uart_write_bytes(UART_PORT, text, strlen(text));
}

static void report_error(const char *kind) {
  char response[96];
  const int length = snprintf(response, sizeof(response),
                              "\r\n+ERROR: %s\r\n\r\nERROR\r\n", kind);
  if (length > 0) {
    uart_write_bytes(UART_PORT, response, (size_t)length);
  }
}

static bool equals_ignore_case(const char *left, const char *right) {
  while (*left && *right) {
    if (toupper((unsigned char)*left) != toupper((unsigned char)*right)) {
      return false;
    }
    ++left;
    ++right;
  }
  return *left == '\0' && *right == '\0';
}

static void handle_type(const char *command) {
  const char *cursor = command + strlen("AT+TYPE=");
  if (*cursor < '0' || *cursor > '9') {
    report_error("INVALID_TYPE_ARGUMENTS");
    return;
  }

  errno = 0;
  char *end = NULL;
  const unsigned long delay_ms = strtoul(cursor, &end, 10);
  if (errno != 0 || end == cursor || delay_ms > UINT32_MAX ||
      (*end != '\0' && *end != ',')) {
    report_error("INVALID_TYPE_ARGUMENTS");
    return;
  }

  const char *text = NULL;
  if (*end == ',')
    text = end + 1;

  switch (hello_keyboard_schedule_type((uint32_t)delay_ms, text)) {
  case HELLO_KEYBOARD_TYPE_OK:
    write_text("\r\nOK\r\n");
    break;
  case HELLO_KEYBOARD_TYPE_NOT_AUTHENTICATED:
    report_error("BLE_NOT_AUTHENTICATED");
    break;
  case HELLO_KEYBOARD_TYPE_BUSY:
    report_error("TYPE_ALREADY_PENDING");
    break;
  case HELLO_KEYBOARD_TYPE_TASK_FAILED:
    report_error("TYPE_TEXT_TOO_LONG_OR_TASK_FAILED");
    break;
  }
}

static void print_module_info(void) {
  esp_chip_info_t chip;
  uint8_t mac[6];
  uint32_t flash_id = 0;
  uint32_t flash_size = 0;

  esp_chip_info(&chip);
  const esp_err_t mac_result = esp_efuse_mac_get_default(mac);
  const esp_err_t id_result = esp_flash_read_id(NULL, &flash_id);
  const esp_err_t size_result = esp_flash_get_size(NULL, &flash_size);

  char output[512];
  int length = snprintf(
      output, sizeof(output),
      "\r\ntactileOS version 0.1.0\r\n"
      "Module: ESP32-WROOM family (exact SKU is not encoded in the SoC)\r\n"
      "SoC: ESP32, %u core(s), silicon revision %u.%u\r\n"
      "Features: WiFi %s, Bluetooth Classic %s, BLE %s, embedded flash %s\r\n"
      "ESP-IDF: %s\r\n",
      (unsigned)chip.cores, (unsigned)(chip.revision / 100),
      (unsigned)(chip.revision % 100),
      (chip.features & CHIP_FEATURE_WIFI_BGN) ? "yes" : "no",
      (chip.features & CHIP_FEATURE_BT) ? "yes" : "no",
      (chip.features & CHIP_FEATURE_BLE) ? "yes" : "no",
      (chip.features & CHIP_FEATURE_EMB_FLASH) ? "yes" : "no",
      esp_get_idf_version());
  if (length > 0) {
    uart_write_bytes(UART_PORT, output, (size_t)length);
  }

  if (mac_result == ESP_OK) {
    length = snprintf(output, sizeof(output),
                      "Base MAC: %02x:%02x:%02x:%02x:%02x:%02x\r\n", mac[0],
                      mac[1], mac[2], mac[3], mac[4], mac[5]);
    if (length > 0)
      uart_write_bytes(UART_PORT, output, (size_t)length);
  } else {
    write_text("Base MAC: unavailable\r\n");
  }
  if (id_result == ESP_OK) {
    length = snprintf(output, sizeof(output),
                      "SPI flash ID: 0x%08" PRIx32 "\r\n", flash_id);
    if (length > 0)
      uart_write_bytes(UART_PORT, output, (size_t)length);
  } else {
    write_text("SPI flash ID: unavailable\r\n");
  }
  if (size_result == ESP_OK) {
    length = snprintf(output, sizeof(output),
                      "SPI flash size: %" PRIu32 " bytes\r\n", flash_size);
    if (length > 0)
      uart_write_bytes(UART_PORT, output, (size_t)length);
  } else {
    write_text("SPI flash size: unavailable\r\n");
  }
  write_text("\r\nOK\r\n");
}

static bool parse_decimal(const char **cursor, int *value) {
  const char *start = *cursor;
  if (**cursor < '0' || **cursor > '9')
    return false;
  errno = 0;
  char *end = NULL;
  const long parsed = strtol(start, &end, 10);
  if (errno != 0 || end == start || parsed > INT32_MAX)
    return false;
  *cursor = end;
  *value = (int)parsed;
  return true;
}

static void handle_gpio(const char *command) {
  if (command[strlen("AT+GPIO")] != '=') {
    report_error("INVALID_GPIO_ARGUMENTS");
    return;
  }
  const char *cursor = command + strlen("AT+GPIO=");
  int pin = 0;
  int value = 0;
  if (!parse_decimal(&cursor, &pin) || *cursor++ != ',' ||
      !parse_decimal(&cursor, &value) || *cursor != '\0') {
    report_error("INVALID_GPIO_ARGUMENTS");
    return;
  }
  if (value != 0 && value != 1) {
    report_error("GPIO_VALUE_OUT_OF_RANGE");
    return;
  }

  for (size_t i = 0; i < sizeof(supported_gpio) / sizeof(supported_gpio[0]);
       ++i) {
    if ((int)supported_gpio[i] == pin) {
      const esp_err_t result = gpio_set_level(supported_gpio[i], value);
      if (result == ESP_OK)
        write_text("\r\nOK\r\n");
      else
        report_error("GPIO_WRITE_FAILED");
      return;
    }
  }
  report_error("GPIO_PIN_UNSUPPORTED");
}

static void handle_command(void) {
  char original[LINE_CAPACITY];
  memcpy(original, line, line_length);
  original[line_length] = '\0';
  for (size_t i = 0; i < line_length; ++i) {
    line[i] = (char)toupper((unsigned char)line[i]);
  }
  line[line_length] = '\0';

  if (equals_ignore_case(line, "AT")) {
    write_text("\r\nOK\r\n");
  } else if (equals_ignore_case(line, "AT+GMR")) {
    print_module_info();
  } else if (equals_ignore_case(line, "AT+RST") ||
             equals_ignore_case(line, "AT-RST")) {
    write_text("\r\nOK\r\n");
    uart_wait_tx_done(UART_PORT, pdMS_TO_TICKS(1000));
    esp_restart();
  } else if (strncmp(line, "AT+TYPE=", strlen("AT+TYPE=")) == 0) {
    handle_type(original);
  } else if (strncmp(line, "AT+GPIO", strlen("AT+GPIO")) == 0) {
    handle_gpio(line);
  } else {
    report_error("UNKNOWN_COMMAND");
  }
}

void at_init(void) {
  line_length = 0;
  discard_until_end = false;
  previous_was_cr = false;
}

void at_receive_byte(uint8_t byte) {
  if (byte == '\n' && previous_was_cr) {
    previous_was_cr = false;
    return;
  }
  if (byte == '\r' || byte == '\n') {
    const bool was_cr = byte == '\r';
    previous_was_cr = was_cr;
    if (discard_until_end) {
      discard_until_end = false;
      line_length = 0;
      report_error("COMMAND_LINE_TOO_LONG");
    } else if (line_length == 0) {
      report_error("EMPTY_COMMAND");
    } else {
      handle_command();
      line_length = 0;
    }
    return;
  }
  previous_was_cr = false;
  if (discard_until_end)
    return;
  if (line_length == LINE_CAPACITY - 1) {
    line_length = 0;
    discard_until_end = true;
    return;
  }
  line[line_length++] = (char)byte;
}
