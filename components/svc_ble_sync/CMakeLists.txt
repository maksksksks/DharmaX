idf_component_register(
    SRCS
        "svc_ble_sync.c"
        "include/ble_state.c"
        "include/ble_advertise.c"
        "include/ble_logs.c"
        "include/ble_gap_handler.c"
        "include/ble_gatt.c"
        "include/ble_notify_parser.c"
        "include/ble_bonds.c"
        "include/ble_config.c"
        "include/ble_power.c"

    INCLUDE_DIRS
        "."

    PRIV_INCLUDE_DIRS
        "include"

    REQUIRES
        freertos
        log
        esp_event
        esp_timer
        bt
        app_core
        svc_store
        svc_config
        nvs_flash
        svc_vibro
        ui
        svc_screen_sleep
        json
)