idf_component_register(
    SRCS "st7305_lcd.c" "font5x7.c" "font_gb2312_16.c" "gb2312_map.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_driver_spi esp_driver_gpio esp_lcd esp_timer
    PRIV_REQUIRES heap
)
