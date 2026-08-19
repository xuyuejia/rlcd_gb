idf_component_register(
    SRCS "tfcard.c"
    INCLUDE_DIRS "include"
    REQUIRES fatfs sdmmc esp_driver_sdmmc vfs
)
