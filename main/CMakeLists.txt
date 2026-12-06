idf_component_register(
    SRCS "main.c" "at.c"
    INCLUDE_DIRS "." "applets"
    REQUIRES bt esp_driver_uart esp_driver_gpio esp_system nvs_flash spi_flash
)
