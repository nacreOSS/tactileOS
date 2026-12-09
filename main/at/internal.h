#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "at.h"
#include "esp_err.h"

void at_write_text(const char *text);
void at_report_error(const char *kind);
void at_registry_init(void);
esp_err_t at_registry_add(const char *name, at_extension_handler_t handler);
bool at_registry_dispatch(const char *name, size_t name_length,
                         const char *arguments);
void at_dispatch_command(const char *input);
void at_handle_gpio_command(const char *command);
void at_print_module_info(void);
