idf_component_register(
    SRCS
        "ui_ScreenAOD.c"
        "screen_aod_logic.c"
        "aod_date.c"
    INCLUDE_DIRS "."
    REQUIRES
        lvgl
        log
        app_core
        ui_resources
        ui
        app_nav
        svc_screen_sleep
)
