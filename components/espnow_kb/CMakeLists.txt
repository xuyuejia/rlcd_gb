idf_component_register(SRCS "espnow_kb.c"
                       INCLUDE_DIRS "."
                       REQUIRES esp_wifi nvs_flash freertos esp_timer)
