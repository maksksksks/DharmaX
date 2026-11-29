idf_component_register(
    SRCS "drv_phtrz.c"
    INCLUDE_DIRS "."
    REQUIRES
        esp_adc
        esp_driver_gpio
        log
        adc_shared
)