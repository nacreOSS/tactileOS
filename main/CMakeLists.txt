idf_component_register(
    SRCS "main.c" "at.c" "applets.c" "bluetooth.c"
         "applets/hello_keyboard.c"
    INCLUDE_DIRS "." "applets"
    REQUIRES bt esp_driver_uart esp_driver_gpio esp_event esp_hid esp_hw_support
            esp_system nvs_flash spi_flash
)
