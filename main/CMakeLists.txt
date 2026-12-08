idf_component_register(
    SRCS "main.c" "at.c" "applets.c" "bluetooth.c"
         "applets/hello_keyboard.c" "applets/joystick_mouse.c"
         "applets/led_blinker.c" "applets/numpad.c"
    INCLUDE_DIRS "." "applets"
    REQUIRES bt esp_adc esp_driver_uart esp_driver_gpio esp_event esp_hid
            esp_hw_support esp_system nvs_flash spi_flash
)
