idf_component_register(
    SRCS "svc_config.c"
    INCLUDE_DIRS "."
    REQUIRES app_core nvs_flash esp_event esp_timer freertos log
)
