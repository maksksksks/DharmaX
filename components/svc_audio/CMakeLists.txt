idf_component_register(
    SRCS "svc_audio.c"
    INCLUDE_DIRS "."
    REQUIRES
        esp_driver_i2s
        esp_driver_gpio
        esp_pm
        sd_card_bsp
        log
        freertos
)