#pragma once

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Календарь одним объектом: без кнопок и меток-детей. Заголовок "<  Месяц Год  >",
 * подписи дней недели, сетка дней (пн первым), кружок на сегодняшнем дне и точка
 * под днями, у которых есть события - всё рисуется в LV_EVENT_DRAW_MAIN,
 * строки берутся из статических таблиц (ни одной аллокации на кадр).
 *
 * Листание: касание левой четверти заголовка - предыдущий месяц, правой - следующий,
 * центра - возврат к месяцу "сегодня". Горизонтальные свайпы не используются:
 * они отданы навигации между экранами. При смене месяца объект шлёт
 * LV_EVENT_VALUE_CHANGED (месяц читается через month_grid_get_shown).
 */
lv_obj_t *month_grid_create(lv_obj_t *parent);

void month_grid_show(lv_obj_t *grid, int year, int month);              // month 1..12
void month_grid_get_shown(lv_obj_t *grid, int *year, int *month);
void month_grid_set_today(lv_obj_t *grid, int year, int month, int day); // day 0 = не выделять
void month_grid_set_marks(lv_obj_t *grid, uint32_t mask);               // бит (d-1) = у дня d есть событие

#ifdef __cplusplus
}
#endif
