#include "applet.h"

#include <stddef.h>

#include "applets/hello_keyboard.h"
#include "esp_log.h"

#define TAG "tactileOS"

static const tactile_applet_t *const applets[] = {
    &hello_keyboard_applet,
};

esp_err_t tactile_applets_start(void) {
  esp_err_t first_error = ESP_OK;
  for (size_t i = 0; i < sizeof(applets) / sizeof(applets[0]); ++i) {
    const tactile_applet_t *applet = applets[i];
    const esp_err_t result = applet->start();
    if (result == ESP_OK) {
      ESP_LOGI(TAG, "Applet started: %s", applet->name);
    } else {
      ESP_LOGE(TAG, "Applet failed to start: %s (%s)", applet->name,
               esp_err_to_name(result));
      if (first_error == ESP_OK)
        first_error = result;
    }
  }
  return first_error;
}
