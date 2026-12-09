#include "at.h"

#include <string.h>

#include "at/internal.h"

#define LINE_CAPACITY 128

static char line[LINE_CAPACITY];
static size_t line_length;
static bool discard_until_end;
static bool previous_was_cr;

void at_init(void) {
  line_length = 0;
  discard_until_end = false;
  previous_was_cr = false;
  at_registry_init();
}

void at_receive_byte(uint8_t byte) {
  if (byte == '\n' && previous_was_cr) {
    previous_was_cr = false;
    return;
  }
  if (byte == '\r' || byte == '\n') {
    previous_was_cr = byte == '\r';
    if (discard_until_end) {
      discard_until_end = false;
      line_length = 0;
      at_report_error("COMMAND_LINE_TOO_LONG");
    } else if (line_length == 0) {
      at_report_error("EMPTY_COMMAND");
    } else {
      line[line_length] = '\0';
      at_dispatch_command(line);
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
