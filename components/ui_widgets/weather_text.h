#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>
#include "svc_store.h"

/**
 * Тексты экранов погоды (ТЗ п. 4.2, 4.3). Чистые функции без LVGL: тестируются на хосте.
 * Таблицы текстов статические (в flash), форматирование - в фиксированные буферы, без аллокаций.
 */

#define WEATHER_STALE_SEC (3 * 3600)     // данные старше 3 часов считаются устаревшими

const char *weather_cond_text(uint8_t cd);        // полный текст по табл. п. 1.2; вне 0..11 -> "Пасмурно"
const char *weather_cond_short(uint8_t cd);       // до 9 символов, для таблицы прогноза
const char *weather_prec_type_text(uint8_t pt);   // нет / Дождь / Дождь/снег / Снег / Град
const char *weather_part_name(uint8_t part);      // Ночь / Утро / День / Вечер

/** Устарел ли отчёт: now_local - ts > 3 ч (ts == 0, то есть неизвестно - не устарел). */
bool weather_is_stale(const weather_report_t *r, time_t now_local);

// --- Экран 1 «Погода сейчас» ---
typedef struct {
    char loc[44];
    char temp[8];            // "-3" (шрифт только цифры, минус и точка); "--" если нет значения
    char cond[40];
    char feels[8];           // "-8°"
    char wind[16];           // "4.4 м/с"
    char pressure[16];       // "752 мм"
    char cloud[8];           // "75%"
    char precip[40];         // "нет" / "Снег, 50%"
    char updated[64];        // "Обновлено 14:37" (+ " (устарело)")
    bool stale;
} weather_now_view_t;

void weather_format_now(const weather_report_t *r, time_t now_local, weather_now_view_t *out);

// --- Экран 2 «Прогноз» ---
typedef struct {
    const char *part;        // static
    const char *cond;        // static, короткий
    char temp[8];            // "-2°"
    char feels[8];           // "-6°"
    char prec_mm[12];        // "0.4 мм"
    char prec_pct[8];        // "30%"
    char wind[10];           // "3 м/с"
} weather_part_view_t;

void weather_format_part(const weather_part_t *p, weather_part_view_t *out);
