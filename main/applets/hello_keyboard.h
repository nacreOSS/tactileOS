#pragma once

#include <stdint.h>

typedef enum {
  HELLO_KEYBOARD_TYPE_OK,
  HELLO_KEYBOARD_TYPE_NOT_AUTHENTICATED,
  HELLO_KEYBOARD_TYPE_BUSY,
  HELLO_KEYBOARD_TYPE_TASK_FAILED,
} hello_keyboard_type_result_t;

void hello_keyboard_init(void);
hello_keyboard_type_result_t hello_keyboard_schedule_type(uint32_t delay_ms,
                                                          const char *text);
