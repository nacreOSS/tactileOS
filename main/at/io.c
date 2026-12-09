#include "internal.h"

#include <stdio.h>
#include <string.h>

#include "driver/uart.h"

#define UART_PORT UART_NUM_0

void at_write_text(const char *text) {
  if (text != NULL)
    uart_write_bytes(UART_PORT, text, strlen(text));
}

void at_report_error(const char *kind) {
  char response[96];
  const int length = snprintf(response, sizeof(response),
                              "\r\n+ERROR: %s\r\n\r\nERROR\r\n", kind);
  if (length > 0)
    uart_write_bytes(UART_PORT, response, (size_t)length);
}

void at_respond_ok(void) { at_write_text("\r\nOK\r\n"); }

void at_respond_error(const char *kind) { at_report_error(kind); }

void at_write_unsolicited(const char *text) { at_write_text(text); }
