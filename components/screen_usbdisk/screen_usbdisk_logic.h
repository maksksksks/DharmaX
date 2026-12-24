#pragma once

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

// Дескриптор для app_nav: { "usbdisk", screen_usbdisk_create, screen_usbdisk_destroy }.
// Экран-заглушка режима «USB-диск» (ТЗ п. 5.3): состояние, ограничения и кнопка «Отключить». Из него нет жестов
// навигации: выйти можно только кнопкой, отключением кабеля или перезагрузкой после остановки режима.
lv_obj_t *screen_usbdisk_create(void);
void screen_usbdisk_destroy(lv_obj_t *scr);

#ifdef __cplusplus
}
#endif
