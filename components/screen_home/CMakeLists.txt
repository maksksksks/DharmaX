idf_component_register(
    SRCS
        "ui_ScreenHome.c"
        "screen_home_logic.c"
    INCLUDE_DIRS "."
    REQUIRES
        lvgl
        log
        app_core
        svc_store
        ui_resources
        ui_widgets
        ui
        app_nav
        esp_event
        svc_screen_sleep
)
