idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
    REQUIRES console nvs_flash driver esp_timer selftest spi_flash st7305_lcd tfcard gb_core cardkb espnow_kb audio_out
)
