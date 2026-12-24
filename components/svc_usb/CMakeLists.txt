idf_component_register(
    SRCS
        "svc_usb.c"
        "usb_debounce.c"
    INCLUDE_DIRS "."
    REQUIRES
        app_core
        esp_event
        esp_timer
        log
        esp_driver_usb_serial_jtag
        svc_config
        sd_card_bsp
)
