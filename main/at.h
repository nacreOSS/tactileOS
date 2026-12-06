#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

typedef void (*at_extension_handler_t)(const char *arguments);

void at_init(void);
void at_receive_byte(uint8_t byte);
// Register an applet command without the AT+ prefix. The handler receives the
// original-case arguments after '=' or an empty string when '=' is absent.
esp_err_t at_register_command(const char *name,
                              at_extension_handler_t handler);
void at_respond_ok(void);
void at_respond_error(const char *kind);
void at_write_unsolicited(const char *text);
