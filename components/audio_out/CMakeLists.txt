idf_component_register(
    SRCS "audio_out.c"
    INCLUDE_DIRS "include"
    REQUIRES driver esp_driver_i2s esp_driver_i2c esp_codec_dev nvs_flash
)
