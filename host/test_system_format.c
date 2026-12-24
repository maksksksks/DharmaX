// Хостовый тест форматирования экрана «Система» (ТЗ п. 3.4): чистый system_format.c, без LVGL и IDF
#include <string.h>
#include "test_common.h"
#include "system_format.h"

static sys_info_t full(void)
{
    sys_info_t i;
    memset(&i, 0, sizeof(i));
    strcpy(i.chip_model, "ESP32-S3"); i.cores = 2; i.chip_rev = 2; i.cpu_mhz = 240;
    i.temp_valid = true; i.temp_c = 42.46f;
    strcpy(i.fw_version, "1.4.2"); strcpy(i.fw_date, "Dec 19 2026"); strcpy(i.fw_time, "21:50:07");
    strcpy(i.idf, "v5.5.4"); i.reset_reason = 1; i.uptime_us = (int64_t)(3 * 3600 + 25 * 60 + 9) * 1000000;
    i.flash_bytes = 16u << 20; strcpy(i.flash_speed, "80m");
    i.heap_free = 182 * 1024; i.heap_min = 150 * 1024; i.heap_largest = 96 * 1024;
    i.psram_total = 8u << 20; i.psram_free = (uint32_t)(7.9 * 1048576);
    i.cnt_notif = 3; i.cnt_events = 5; i.cnt_news = 12;
    i.batt_valid = true; i.batt_pct = 82; i.batt_v = 4.014f; i.brightness = 70; i.auto_brightness = true;
    i.ble_connected = true; i.rssi_valid = true; i.rssi = -55; i.mtu = 247; i.bonds = 1;
    i.mac[0] = 0xAA; i.mac[1] = 0xBB; i.mac[2] = 0x0C; i.mac[3] = 0x0D; i.mac[4] = 0x0E; i.mac[5] = 0xFF;
    i.sd_mounted = true; i.sd_total = (uint64_t)(14.8 * (1ULL << 30)); i.sd_free = (uint64_t)(12.1 * (1ULL << 30));
    i.tm_local.tm_mday = 28; i.tm_local.tm_mon = 10; i.tm_local.tm_year = 125;
    i.tm_local.tm_hour = 14; i.tm_local.tm_min = 5; i.tm_local.tm_sec = 3;
    strcpy(i.tz_name, "MSK"); i.time_synced = true;
    return i;
}

int main(void)
{
    sys_view_t v;
    sys_info_t i = full();
    system_format(&i, &v);
    CHECK(strcmp(v.val[SYS_ROW_CHIP], "ESP32-S3, 2 яд., rev v0.2") == 0);
    CHECK(strcmp(v.val[SYS_ROW_CPU], "240 МГц") == 0);
    CHECK(strcmp(v.val[SYS_ROW_TEMP], "42.5 °C") == 0);
    CHECK(strcmp(v.val[SYS_ROW_BUILD], "Dec 19 2026 21:50:07") == 0);
    CHECK(strcmp(v.val[SYS_ROW_RESET], "Включение питания") == 0);
    CHECK(strcmp(v.val[SYS_ROW_UPTIME], "03:25:09") == 0);
    CHECK(strcmp(v.val[SYS_ROW_FLASH], "16.0 МБ, 80m") == 0);
    CHECK(strcmp(v.val[SYS_ROW_HEAP], "182 / 150 / 96 КБ") == 0);
    CHECK(strcmp(v.val[SYS_ROW_PSRAM], "8.0 МБ / 7.9 МБ") == 0);
    CHECK(strcmp(v.val[SYS_ROW_STORE], "3 / 5 / 12") == 0);
    CHECK(strcmp(v.val[SYS_ROW_BATT], "82%, 4.01 В") == 0);
    CHECK(strcmp(v.val[SYS_ROW_BRIGHT], "70%, авто: да") == 0);
    CHECK(strcmp(v.val[SYS_ROW_BLE], "подключён, -55 дБм, MTU 247, пар: 1") == 0);
    CHECK(strcmp(v.val[SYS_ROW_MAC], "AA:BB:0C:0D:0E:FF") == 0);
    CHECK(strcmp(v.val[SYS_ROW_SD], "14.8 ГБ, свободно 12.1 ГБ, FAT") == 0);
    CHECK(strcmp(v.val[SYS_ROW_DATE], "28.11.2025") == 0);
    CHECK(strcmp(v.val[SYS_ROW_TIME], "14:05:03") == 0);
    CHECK(strcmp(v.val[SYS_ROW_TZ], "MSK") == 0);
    CHECK(strcmp(v.val[SYS_ROW_SYNC], "да") == 0);

    // Нет PSRAM, SD, батареи, связи, датчика температуры: без падений, понятный текст
    i = full();
    i.psram_total = 0; i.sd_mounted = false; i.batt_valid = false; i.ble_connected = false; i.temp_valid = false;
    i.time_synced = false; i.tz_name[0] = 0; i.fw_version[0] = 0; i.flash_speed[0] = 0; i.auto_brightness = false;
    system_format(&i, &v);
    CHECK(strcmp(v.val[SYS_ROW_PSRAM], "нет") == 0);
    CHECK(strcmp(v.val[SYS_ROW_SD], "нет карты") == 0);
    CHECK(strcmp(v.val[SYS_ROW_BATT], "нет данных") == 0);
    CHECK(strcmp(v.val[SYS_ROW_BLE], "нет связи, пар: 1") == 0);
    CHECK(strcmp(v.val[SYS_ROW_TEMP], "—") == 0);
    CHECK(strcmp(v.val[SYS_ROW_SYNC], "нет") == 0);
    CHECK(strcmp(v.val[SYS_ROW_TZ], "UTC") == 0);
    CHECK(strcmp(v.val[SYS_ROW_FW], "—") == 0);
    CHECK(strcmp(v.val[SYS_ROW_FLASH], "16.0 МБ") == 0);

    // Подключён, но RSSI неизвестен
    i = full(); i.rssi_valid = false;
    system_format(&i, &v);
    CHECK(strcmp(v.val[SYS_ROW_BLE], "подключён, —, MTU 247, пар: 1") == 0);

    // Крайние значения: сутки аптайма, неизвестная причина сброса, огромные размеры, все строки терминированы
    i = full(); i.uptime_us = (int64_t)(5 * 86400 + 3600 + 61) * 1000000; i.reset_reason = 99;
    i.sd_total = 2ULL << 40; i.sd_free = 1ULL << 40; i.flash_bytes = 0xFFFFFFFFu;
    system_format(&i, &v);
    CHECK(strcmp(v.val[SYS_ROW_UPTIME], "5 д 01:01:01") == 0);
    CHECK(strcmp(v.val[SYS_ROW_RESET], "Неизвестно") == 0);
    for (int r = 0; r < SYS_ROW_COUNT; r++) CHECK(strlen(v.val[r]) < SYS_VAL_LEN && v.val[r][0] != 0);

    char b[16];
    system_format_bytes(0, b, sizeof(b));          CHECK(strcmp(b, "0 Б") == 0);
    system_format_bytes(1023, b, sizeof(b));       CHECK(strcmp(b, "1023 Б") == 0);
    system_format_bytes(1536, b, sizeof(b));       CHECK(strcmp(b, "1.5 КБ") == 0);
    system_format_bytes(5ULL << 30, b, sizeof(b)); CHECK(strcmp(b, "5.0 ГБ") == 0);
    for (int r = 0; r <= 15; r++) CHECK(strcmp(system_reset_reason_text(r), "") != 0);
    TEST_DONE();
}
