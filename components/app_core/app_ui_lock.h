#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Мост к LVGL-мьютексу для кода, который трогает виджеты НЕ из LVGL-задачи
 * (обработчики esp_event). Мьютекс принадлежит main.c, он регистрирует его
 * через app_ui_lock_set(). Без регистрации lock/unlock - пустышки.
 *
 * ВАЖНО: обработчик, который держит подписку экрана, обязан брать блокировку
 * с ТАЙМАУТОМ (не -1). destroy() вызывается под LVGL-мьютексом и в
 * app_evt_unsubscribe() ждёт завершения обработчика; обработчик с вечным
 * ожиданием мьютекса дал бы взаимную блокировку.
 */
void app_ui_lock_set(bool (*lock)(int timeout_ms), void (*unlock)(void));
bool app_ui_lock(int timeout_ms);
void app_ui_unlock(void);

#ifdef __cplusplus
}
#endif
