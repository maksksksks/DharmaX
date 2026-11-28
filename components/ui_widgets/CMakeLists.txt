idf_component_register(
    SRCS "card_feed.c" "store_feed.c" "month_grid.c"
    INCLUDE_DIRS "."
    REQUIRES
        lvgl
        log
        ui
        app_core
        svc_store
)
