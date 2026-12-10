#include "internal.h"

#include <stdbool.h>
#include <time.h>

#include "esp_netif_sntp.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define CLOCK_VALID_AFTER ((time_t)1704067200) // 2024-01-01 UTC
#define TIME_SYNC_TIMEOUT_MS 15000

static bool sntp_initialized;

esp_err_t tactile_network_ensure_time(void) {
  if (time(NULL) >= CLOCK_VALID_AFTER)
    return ESP_OK;

  if (!sntp_initialized) {
    esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    config.wait_for_sync = true;
    const esp_err_t result = esp_netif_sntp_init(&config);
    if (result != ESP_OK)
      return result;
    sntp_initialized = true;
  }

  const esp_err_t result =
      esp_netif_sntp_sync_wait(pdMS_TO_TICKS(TIME_SYNC_TIMEOUT_MS));
  if (result != ESP_OK || time(NULL) < CLOCK_VALID_AFTER)
    return result == ESP_OK ? ESP_ERR_INVALID_STATE : result;
  return ESP_OK;
}
