idf_component_register(
    SRCS "gb_engine.c" "minigb_apu/minigb_apu.c"
    INCLUDE_DIRS "." "include" "minigb_apu"
    REQUIRES st7305_lcd gb_common esp_timer audio_out battery
)
