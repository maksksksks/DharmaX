idf_component_register(
    SRCS "ui_usb_menu.c"
    INCLUDE_DIRS "."
    REQUIRES
        lvgl
        log
        app_core
        ui
        ui_resources
        svc_usb
        svc_screen_sleep
        sd_card_bsp
        app_nav
        svc_vibro
)
