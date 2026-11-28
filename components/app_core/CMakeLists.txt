idf_component_register(
    SRCS "app_events.c" "app_ui_lock.c"
    INCLUDE_DIRS "."
    REQUIRES 
        esp_event
)