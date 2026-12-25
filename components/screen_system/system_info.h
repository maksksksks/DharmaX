#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

/**
 * Снимок состояния устройства для экрана «Система» (ТЗ п. 3.4).
 * Все поля - «сырые» значения; превращение в строки делает system_format.c (чистый код, тестируется на хосте).
 * Заполняет system_info_collect() - единственное место, которое знает про ESP-IDF и остальные сервисы.
 */
typedef struct {
    // --- Устройство ---
    char     chip_model[16];
    uint8_t  cores;
    uint16_t chip_rev;          // major * 100 + minor (формат esp_chip_info_t.revision)
    uint32_t cpu_mhz;
    bool     temp_valid;
    float    temp_c;
    char     fw_version[32];
    char     fw_date[16];
    char     fw_time[16];
    char     idf[24];
    int      reset_reason;      // значение esp_reset_reason_t
    int64_t  uptime_us;
    // --- Память ---
    uint32_t flash_bytes;
    char     flash_speed[8];    // "80m"; пусто, если неизвестна
    uint32_t heap_free, heap_min, heap_largest;
    uint32_t psram_total, psram_free;
    uint32_t cnt_notif, cnt_events, cnt_news;
    // --- Питание ---
    bool     batt_valid;
    int      batt_pct;
    float    batt_v;
    uint8_t  brightness;        // %
    bool     auto_brightness;
    // --- Связь ---
    bool     ble_connected;
    bool     rssi_valid;
    int      rssi;
    uint16_t mtu;
    int      bonds;
    uint8_t  mac[6];
    // --- Карта SD ---
    bool     sd_mounted;
    bool     sd_usb;            // карту целиком держит USB-хост (режим «USB-диск»)
    uint64_t sd_total, sd_free;
    // --- Время ---
    time_t   now;
    struct tm tm_local;
    char     tz_name[12];
    bool     time_synced;
} sys_info_t;

/** Собрать снимок (вызывается из таймера экрана раз в 2 с). */
void system_info_collect(sys_info_t *out);

/** Датчик температуры чипа: включается при открытии экрана и выключается при закрытии. */
void system_info_sensor_start(void);
void system_info_sensor_stop(void);
