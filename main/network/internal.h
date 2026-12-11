#pragma once

#include "esp_err.h"

// Synchronizes the system clock before validating TLS server certificates.
esp_err_t tactile_network_ensure_time(void);
