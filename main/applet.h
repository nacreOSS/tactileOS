#pragma once

#include "esp_err.h"

typedef struct {
  const char *name;
  esp_err_t (*start)(void);
} tactile_applet_t;

esp_err_t tactile_applets_start(void);
