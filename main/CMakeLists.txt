idf_component_register(
    SRCS "main.c" "network/wifi.c" "network/http.c" "network/mqtt.c"
         "network/time_sync.c"
         "at.c" "at/io.c" "at/registry.c" "at/dispatch.c"
         "at/gpio_command.c" "at/info.c" "applets.c" "bluetooth.c"
         "bluetooth/init.c" "bluetooth/security.c"
         "bluetooth/advertising.c" "bluetooth/connection.c"
         "bluetooth/gap.c" "bluetooth/gatts.c"
         "applets/hello_keyboard.c" "applets/joystick_mouse.c"
         "applets/led_blinker.c" "applets/numpad.c" "applets/mqtt_led.c"
         "applets/mqtt_rgb.c"
    INCLUDE_DIRS "." "applets" "network"
    REQUIRES app_update bt efuse esp_adc esp_app_format esp_driver_uart
            esp_driver_gpio esp_driver_ledc esp_event esp_hid esp_hw_support esp_psram
            esp_http_client esp_netif esp_system esp_timer esp_wifi heap mbedtls
            mqtt nvs_flash spi_flash
)
