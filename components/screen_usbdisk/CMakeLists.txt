idf_component_register(
    SRCS "screen_usbdisk_logic.c"
    INCLUDE_DIRS "."
    REQUIRES
        lvgl
        log
        app_core
        ui
        ui_resources
        app_nav
        svc_usb
)
