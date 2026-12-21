#pragma once

#include <stddef.h>
#include "system_info.h"

// Строки значений (порядок = порядок вывода на экране)
typedef enum {
    SYS_ROW_CHIP, SYS_ROW_CPU, SYS_ROW_TEMP, SYS_ROW_FW, SYS_ROW_BUILD, SYS_ROW_IDF, SYS_ROW_RESET, SYS_ROW_UPTIME,
    SYS_ROW_FLASH, SYS_ROW_HEAP, SYS_ROW_PSRAM, SYS_ROW_STORE,
    SYS_ROW_BATT, SYS_ROW_BRIGHT,
    SYS_ROW_BLE, SYS_ROW_MAC,
    SYS_ROW_SD,
    SYS_ROW_DATE, SYS_ROW_TIME, SYS_ROW_TZ, SYS_ROW_SYNC,
    SYS_ROW_COUNT
} sys_row_t;

#define SYS_VAL_LEN 72

typedef struct { char val[SYS_ROW_COUNT][SYS_VAL_LEN]; } sys_view_t;

/** Превращает снимок в строки (русский текст, единицы КБ/МБ/ГБ). Без аллокаций, буферы фиксированы. */
void system_format(const sys_info_t *in, sys_view_t *out);

/** Причина сброса -> русский текст (значения esp_reset_reason_t 0..15, остальное - «Неизвестно»). */
const char *system_reset_reason_text(int reason);

/** Размер в байтах -> "512 Б" / "12.5 КБ" / "7.9 МБ" / "14.8 ГБ". */
void system_format_bytes(uint64_t bytes, char *buf, size_t size);
