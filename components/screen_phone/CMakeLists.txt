idf_component_register(
    SRCS
        "ui_ScreenPhone.c"
        "screen_phone_logic.c"
        "player_clock.c"
    INCLUDE_DIRS "."
    REQUIRES
        lvgl
        log
        app_core
        svc_store
        ui_resources
        ui
        app_nav
)
