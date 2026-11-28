#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "svc_store.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Таймер и секундомер как сервис: состояние лежит в svc_store, экран только отображает.
 * Экран можно уничтожить, пока таймер идёт - сигнал всё равно сработает.
 *
 *  - Таймер: один one-shot esp_timer на момент окончания (нет периодических пробуждений).
 *  - Секундомер: тиков вообще нет, прошедшее время считается из esp_timer_get_time() по запросу.
 *
 * Вызывать из одной задачи (LVGL); колбэк окончания таймера работает в задаче esp_timer
 * и меняет только состояние таймера.
 */
void svc_timeutils_init(void);                    // идемпотентна; создаёт esp_timer

// ---- Таймер ----
bool    svc_timer_start(uint32_t seconds);        // false при seconds == 0
void    svc_timer_cancel(void);
int32_t svc_timer_remaining_sec(void);            // секунд до конца (округление вверх); 0 - не идёт

// ---- Секундомер ----
void    svc_sw_start(void);                       // IDLE -> RUNNING (с нуля)
void    svc_sw_pause(void);                       // RUNNING -> PAUSED
void    svc_sw_resume(void);                      // PAUSED -> RUNNING
void    svc_sw_reset(void);                       // PAUSED -> IDLE
bool    svc_sw_lap(void);                         // RUNNING: записать круг; false, если нельзя
int64_t svc_sw_elapsed_us(void);

#ifdef __cplusplus
}
#endif
