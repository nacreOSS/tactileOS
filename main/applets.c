#include "applet.h"

#include <stddef.h>

#include "esp_log.h"

#if CONFIG_TACTILEOS_APPLET_HELLO_KEYBOARD
#include "applets/hello_keyboard.h"
#define STARTUP_APPLET hello_keyboard_applet
#elif CONFIG_TACTILEOS_APPLET_JOYSTICK_MOUSE
#include "applets/joystick_mouse.h"
#define STARTUP_APPLET joystick_mouse_applet
#elif CONFIG_TACTILEOS_APPLET_LED_BLINKER
#include "applets/led_blinker.h"
#define STARTUP_APPLET led_blinker_applet
#elif CONFIG_TACTILEOS_APPLET_NUMPAD
#include "applets/numpad.h"
#define STARTUP_APPLET numpad_applet
#elif CONFIG_TACTILEOS_APPLET_MQTT_LED
#include "applets/mqtt_led.h"
#define STARTUP_APPLET mqtt_led_applet
#elif CONFIG_TACTILEOS_APPLET_MQTT_RGB
#include "applets/mqtt_rgb.h"
#define STARTUP_APPLET mqtt_rgb_applet
#else
#error "Select a tactileOS startup applet"
#endif

#define TAG "tactileOS"

static const tactile_applet_t *const applets[] = {
    &STARTUP_APPLET,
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
