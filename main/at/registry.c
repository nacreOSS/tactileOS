#include "internal.h"

#include <ctype.h>
#include <string.h>

#define MAX_EXTENSION_COMMANDS 16
#define COMMAND_NAME_CAPACITY 16

typedef struct {
  char name[COMMAND_NAME_CAPACITY];
  at_extension_handler_t handler;
} extension_command_t;

static extension_command_t extension_commands[MAX_EXTENSION_COMMANDS];
static size_t extension_command_count;

static bool equals_ignore_case(const char *left, const char *right) {
  while (*left && *right) {
    if (toupper((unsigned char)*left) != toupper((unsigned char)*right))
      return false;
    ++left;
    ++right;
  }
  return *left == '\0' && *right == '\0';
}

void at_registry_init(void) { extension_command_count = 0; }

esp_err_t at_register_command(const char *name,
                              at_extension_handler_t handler) {
  return at_registry_add(name, handler);
}

esp_err_t at_registry_add(const char *name, at_extension_handler_t handler) {
  if (name == NULL || handler == NULL || name[0] == '\0')
    return ESP_ERR_INVALID_ARG;
  const size_t name_length = strlen(name);
  if (name_length >= COMMAND_NAME_CAPACITY)
    return ESP_ERR_INVALID_SIZE;
  if (extension_command_count >= MAX_EXTENSION_COMMANDS)
    return ESP_ERR_NO_MEM;
  for (size_t i = 0; i < name_length; ++i) {
    if (!isalnum((unsigned char)name[i]))
      return ESP_ERR_INVALID_ARG;
  }
  for (size_t i = 0; i < extension_command_count; ++i) {
    if (equals_ignore_case(name, extension_commands[i].name))
      return ESP_ERR_INVALID_STATE;
  }
  if (equals_ignore_case(name, "AT") || equals_ignore_case(name, "GMR") ||
      equals_ignore_case(name, "RST") || equals_ignore_case(name, "GPIO"))
    return ESP_ERR_INVALID_STATE;

  extension_command_t *entry = &extension_commands[extension_command_count++];
  for (size_t i = 0; i <= name_length; ++i)
    entry->name[i] = (char)toupper((unsigned char)name[i]);
  entry->handler = handler;
  return ESP_OK;
}

bool at_registry_dispatch(const char *name, size_t name_length,
                          const char *arguments) {
  for (size_t i = 0; i < extension_command_count; ++i) {
    const extension_command_t *entry = &extension_commands[i];
    if (strlen(entry->name) == name_length &&
        strncmp(name, entry->name, name_length) == 0) {
      entry->handler(arguments);
      return true;
    }
  }
  return false;
}
