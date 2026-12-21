#pragma once

#include "lvgl.h"
#include "svc_store.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Таблица прогноза 4 строки x 5 колонок одним объектом (ТЗ п. 4.3), рисуется в LV_EVENT_DRAW_MAIN
 * по образцу month_grid.c. Подписи колонок и названия времени суток - статические строки; числа
 * форматируются один раз в weather_table_set() в буфер, выделенный при создании (на кадр - ни одной аллокации).
 *
 * Объект 280 x 318: заголовок 26 px, затем 4 строки по 72 px. Если parts_count < 4 - лишние строки не рисуются.
 */
#define WEATHER_TABLE_W 280
#define WEATHER_TABLE_H (26 + 4 * 72 + 4)

lv_obj_t *weather_table_create(lv_obj_t *parent);

/** r == NULL или parts_count == 0 - таблица пустая. Перерисовка только если содержимое изменилось. */
void weather_table_set(lv_obj_t *obj, const weather_report_t *r);

#ifdef __cplusplus
}
#endif
