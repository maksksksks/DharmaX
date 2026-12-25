#include "system_format.h"

#include <stdio.h>
#include <string.h>

const char *system_reset_reason_text(int reason)
{
    switch (reason) {
    case 1:  return "Включение питания";
    case 2:  return "Внешний сброс";
    case 3:  return "Программный сброс";
    case 4:  return "Сбой (panic)";
    case 5:  return "Сторожевой таймер (прерывания)";
    case 6:  return "Сторожевой таймер (задача)";
    case 7:  return "Сторожевой таймер";
    case 8:  return "Выход из глубокого сна";
    case 9:  return "Просадка питания";
    case 10: return "SDIO";
    case 11: return "USB";
    case 12: return "JTAG";
    case 13: return "Ошибка eFuse";
    case 14: return "Сбой питания";
    case 15: return "Зависание CPU";
    default: return "Неизвестно";
    }
}

void system_format_bytes(uint64_t bytes, char *buf, size_t size)
{
    if (bytes >= (1ULL << 30))      snprintf(buf, size, "%.1f ГБ", (double)bytes / (1ULL << 30));
    else if (bytes >= (1ULL << 20)) snprintf(buf, size, "%.1f МБ", (double)bytes / (1ULL << 20));
    else if (bytes >= (1ULL << 10)) snprintf(buf, size, "%.1f КБ", (double)bytes / (1ULL << 10));
    else                            snprintf(buf, size, "%u Б", (unsigned)bytes);
}

#define SET(row, ...) snprintf(out->val[row], SYS_VAL_LEN, __VA_ARGS__)

void system_format(const sys_info_t *in, sys_view_t *out)
{
    memset(out, 0, sizeof(*out));

    // ---------------- Устройство ----------------
    SET(SYS_ROW_CHIP, "%s, %d яд., rev v%d.%d", in->chip_model[0] ? in->chip_model : "ESP32",
        in->cores, in->chip_rev / 100, in->chip_rev % 100);
    SET(SYS_ROW_CPU, "%u МГц", (unsigned)in->cpu_mhz);
    if (in->temp_valid) SET(SYS_ROW_TEMP, "%.1f °C", in->temp_c);
    else                SET(SYS_ROW_TEMP, "—");
    SET(SYS_ROW_FW, "%s", in->fw_version[0] ? in->fw_version : "—");
    SET(SYS_ROW_BUILD, "%s %s", in->fw_date, in->fw_time);
    SET(SYS_ROW_IDF, "%s", in->idf[0] ? in->idf : "—");
    SET(SYS_ROW_RESET, "%s", system_reset_reason_text(in->reset_reason));
    {
        int64_t sec = in->uptime_us / 1000000;
        int d = (int)(sec / 86400), h = (int)((sec / 3600) % 24), m = (int)((sec / 60) % 60), s = (int)(sec % 60);
        if (d > 0) SET(SYS_ROW_UPTIME, "%d д %02d:%02d:%02d", d, h, m, s);
        else       SET(SYS_ROW_UPTIME, "%02d:%02d:%02d", h, m, s);
    }

    // ---------------- Память ----------------
    {
        char sz[16];
        system_format_bytes(in->flash_bytes, sz, sizeof(sz));
        if (in->flash_speed[0]) SET(SYS_ROW_FLASH, "%s, %s", sz, in->flash_speed);
        else                    SET(SYS_ROW_FLASH, "%s", sz);
    }
    SET(SYS_ROW_HEAP, "%u / %u / %u КБ", (unsigned)(in->heap_free / 1024), (unsigned)(in->heap_min / 1024),
        (unsigned)(in->heap_largest / 1024));
    if (in->psram_total == 0) {
        SET(SYS_ROW_PSRAM, "нет");
    } else {
        char a[16], b[16];
        system_format_bytes(in->psram_total, a, sizeof(a));
        system_format_bytes(in->psram_free, b, sizeof(b));
        SET(SYS_ROW_PSRAM, "%s / %s", a, b);
    }
    SET(SYS_ROW_STORE, "%u / %u / %u", (unsigned)in->cnt_notif, (unsigned)in->cnt_events, (unsigned)in->cnt_news);

    // ---------------- Питание ----------------
    if (in->batt_valid) SET(SYS_ROW_BATT, "%d%%, %.2f В", in->batt_pct, in->batt_v);
    else                SET(SYS_ROW_BATT, "нет данных");
    SET(SYS_ROW_BRIGHT, "%u%%, авто: %s", (unsigned)in->brightness, in->auto_brightness ? "да" : "нет");

    // ---------------- Связь ----------------
    if (!in->ble_connected) {
        SET(SYS_ROW_BLE, "нет связи, пар: %d", in->bonds);
    } else {
        char rssi[16];
        if (in->rssi_valid) snprintf(rssi, sizeof(rssi), "%d дБм", in->rssi);
        else                snprintf(rssi, sizeof(rssi), "—");
        SET(SYS_ROW_BLE, "подключён, %s, MTU %u, пар: %d", rssi, (unsigned)in->mtu, in->bonds);
    }
    SET(SYS_ROW_MAC, "%02X:%02X:%02X:%02X:%02X:%02X", in->mac[0], in->mac[1], in->mac[2], in->mac[3], in->mac[4], in->mac[5]);

    // ---------------- Карта SD ----------------
    if (in->sd_usb) {                              // карта у компьютера: свободное место не видно
        char t[16];
        system_format_bytes(in->sd_total, t, sizeof(t));
        if (in->sd_total > 0) SET(SYS_ROW_SD, "занята USB-диском, %s", t);
        else                  SET(SYS_ROW_SD, "занята USB-диском");
    } else if (!in->sd_mounted) {
        SET(SYS_ROW_SD, "нет карты");
    } else {
        char t[16], f[16];
        system_format_bytes(in->sd_total, t, sizeof(t));
        system_format_bytes(in->sd_free, f, sizeof(f));
        SET(SYS_ROW_SD, "%s, свободно %s, FAT", t, f);
    }

    // ---------------- Время ----------------
    SET(SYS_ROW_DATE, "%02d.%02d.%04d", in->tm_local.tm_mday, in->tm_local.tm_mon + 1, in->tm_local.tm_year + 1900);
    SET(SYS_ROW_TIME, "%02d:%02d:%02d", in->tm_local.tm_hour, in->tm_local.tm_min, in->tm_local.tm_sec);
    SET(SYS_ROW_TZ, "%s", in->tz_name[0] ? in->tz_name : "UTC");
    SET(SYS_ROW_SYNC, "%s", in->time_synced ? "да" : "нет");
}
