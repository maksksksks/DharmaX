idf_component_register(
    SRCS "svc_timeutils.c"
    INCLUDE_DIRS "."
    REQUIRES app_core svc_store svc_vibro esp_timer log
)
