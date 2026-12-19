#pragma once

#include <stdbool.h>
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Уровень сигнала телефона одним объектом (ТЗ п. 3.1): 4 столбика 6 px, зазор 3 px,
 * высоты 5/9/13/17 px по нижней границе + справа текст "NN%" шрифтом 14 cyrillic.
 * Всё рисуется в LV_EVENT_DRAW_MAIN, дочерних объектов, аллокаций и таймеров нет;
 * состояние лежит прямо в user_data объекта (кодируется в числе).
 *
 * Высота объекта 20 px. Ширина SIGNAL_BARS_W: столбики (33 px) + зазор + текст "100%"
 * (~32 px) не помещаются в 44 px из ТЗ, поэтому объект шире, а группа центруется внутри него.
 */
#define SIGNAL_BARS_W 84
#define SIGNAL_BARS_H 20

lv_obj_t *signal_bars_create(lv_obj_t *parent);

/**
 * link == false                -> все столбики неактивны, вместо процентов "—"
 * link, signal_percent < 0     -> столбики неактивны, текст "?"
 * иначе                        -> активных ceil(signal/25) (25->1, 50->2, 75->3, 100->4), текст "NN%"
 * Перерисовка только если состояние изменилось.
 */
void signal_bars_set(lv_obj_t *obj, bool link, int signal_percent);

/** Сколько столбиков горит (0..4) - вынесено для теста. */
int signal_bars_active_count(bool link, int signal_percent);

#ifdef __cplusplus
}
#endif
