// Сбор данных для экрана «Система» (ТЗ п. 3.4). Только целевая платформа: здесь все обращения к ESP-IDF и сервисам.
#include "system_info.h"

#include <string.h>

#include "bsp_display.h"
#include "driver/temperature_sensor.h"
#include "esp_app_desc.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_heap_caps.h"
#include "esp_idf_version.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_private/esp_clk.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "sd_card_bsp.h"
#include "svc_ble_sync.h"
#include "svc_config.h"
#include "svc_store.h"

static const char *TAG = "SYS_INFO";

// Числовые значения причин сброса зашиты в system_format.c; тут проверяем, что IDF их не поменял
_Static_assert(ESP_RST_POWERON == 1 && ESP_RST_SW == 3 && ESP_RST_PANIC == 4 && ESP_RST_BROWNOUT == 9,
               "esp_reset_reason_t изменился: обновите system_reset_reason_text()");

static temperature_sensor_handle_t s_temp = NULL;

void system_info_sensor_start(void)
{
    sd_card_probe_async();           // карта не смонтирована: проверяем в фоне, значение появится в течение пары секунд
    if (s_temp) return;
    temperature_sensor_config_t cfg = TEMPERATURE_SENSOR_CONFIG_DEFAULT(-10, 80);
    if (temperature_sensor_install(&cfg, &s_temp) != ESP_OK) { s_temp = NULL; return; }
    if (temperature_sensor_enable(s_temp) != ESP_OK) {
        temperature_sensor_uninstall(s_temp);
        s_temp = NULL;
    }
}

void system_info_sensor_stop(void)
{
    if (!s_temp) return;
    temperature_sensor_disable(s_temp);
    temperature_sensor_uninstall(s_temp);
    s_temp = NULL;
}

void system_info_collect(sys_info_t *o)
{
    memset(o, 0, sizeof(*o));

    // --- Устройство ---
    esp_chip_info_t ci;
    esp_chip_info(&ci);
    strlcpy(o->chip_model, ci.model == CHIP_ESP32S3 ? "ESP32-S3" : "ESP32", sizeof(o->chip_model));
    o->cores = ci.cores;
    o->chip_rev = ci.revision;
    o->cpu_mhz = (uint32_t)(esp_clk_cpu_freq() / 1000000);
    if (s_temp) {
        float t;
        if (temperature_sensor_get_celsius(s_temp, &t) == ESP_OK) { o->temp_valid = true; o->temp_c = t; }
    }
    const esp_app_desc_t *d = esp_app_get_description();
    if (d) {
        strlcpy(o->fw_version, d->version, sizeof(o->fw_version));
        strlcpy(o->fw_date, d->date, sizeof(o->fw_date));
        strlcpy(o->fw_time, d->time, sizeof(o->fw_time));
    }
    strlcpy(o->idf, esp_get_idf_version(), sizeof(o->idf));
    o->reset_reason = (int)esp_reset_reason();
    o->uptime_us = esp_timer_get_time();

    // --- Память ---
    esp_flash_get_size(NULL, &o->flash_bytes);
#ifdef CONFIG_ESPTOOLPY_FLASHFREQ
    strlcpy(o->flash_speed, CONFIG_ESPTOOLPY_FLASHFREQ, sizeof(o->flash_speed));   // esp_flash_get_speed в IDF нет: частота из Kconfig
#endif
    o->heap_free = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
    o->heap_min = (uint32_t)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
    o->heap_largest = (uint32_t)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
    o->psram_total = (uint32_t)heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
    o->psram_free = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    o->cnt_notif = (uint32_t)store_count_notifications();
    o->cnt_events = (uint32_t)store_count_events();
    o->cnt_news = (uint32_t)store_count_news();

    // --- Питание ---
    battery_data_t b;
    if (store_get_battery(&b)) { o->batt_valid = true; o->batt_pct = b.percent; o->batt_v = b.voltage; }
    o->brightness = bsp_display_get_brightness();
    o->auto_brightness = svc_config_get_bool(CFG_AUTO_BRIGHTNESS);

    // --- Связь ---
    svc_ble_link_info_t li;
    svc_ble_get_link_info(&li);
    o->ble_connected = store_get_link();
    int8_t rssi;
    if (o->ble_connected && store_get_rssi(&rssi)) { o->rssi_valid = true; o->rssi = rssi; }
    else if (li.rssi_valid) { o->rssi_valid = true; o->rssi = li.rssi; }
    o->mtu = li.mtu;
    o->bonds = li.bonds;
    o->time_synced = li.time_synced;
    if (esp_read_mac(o->mac, ESP_MAC_BT) != ESP_OK) ESP_LOGW(TAG, "MAC BT не прочитан");

    // --- Карта SD ---
    // Карту монтирует только экран SD, поэтому здесь sd_card_is_mounted() почти всегда false. Берём живые данные, если
    // карта смонтирована, иначе результат последней проверки (sd_card_probe_async() запускается при открытии экрана)
    o->sd_usb = sd_card_is_usb_owned();
    sd_card_info_t sdi;
    if (sd_card_get_info(&sdi)) {
        o->sd_mounted = true;
        o->sd_total = sdi.total_bytes;
        o->sd_free = sdi.free_bytes;
    }

    // --- Время ---
    o->now = time(NULL);
    localtime_r(&o->now, &o->tm_local);
    strftime(o->tz_name, sizeof(o->tz_name), "%Z", &o->tm_local);
}
