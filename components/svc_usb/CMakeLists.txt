# Зависимость esp_tinyusb подключает менеджер компонентов через idf_component.yml этого компонента (она сама попадает
# в requirements). Условное «if(CONFIG_...) list(APPEND REQUIRES ...)» тут не работает: на этапе разбора requirements
# sdkconfig ещё не загружен. Сам режим «USB-диск» включается в menuconfig (CONFIG_TINYUSB_MSC_ENABLED).
idf_component_register(
    SRCS
        "svc_usb.c"
        "svc_usb_msc.c"
        "usb_debounce.c"
        "usb_msc_fsm.c"
    INCLUDE_DIRS "."
    REQUIRES
        app_core
        esp_event
        esp_timer
        log
        esp_driver_usb_serial_jtag
        svc_config
        sd_card_bsp
        freertos
        esp_system
        hal
        svc_audio
)
