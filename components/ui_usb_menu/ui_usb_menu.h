#pragma once

#include <stdbool.h>
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Оверлей выбора режима USB (ТЗ п. 5.2). Живёт на lv_layer_top() поверх любого экрана и не трогает стек навигатора.
 *
 * ui_usb_menu_init() подписывается на EVT_USB_PLUGGED / EVT_USB_UNPLUGGED: при подключении будит экран
 * (svc_screen_sleep_wake_up) и показывает меню, при отключении убирает. show/hide/is_open - только под LVGL-блокировкой.
 */
void ui_usb_menu_init(void);
void ui_usb_menu_show(void);
void ui_usb_menu_hide(void);
bool ui_usb_menu_is_open(void);

#define UI_USB_MENU_AUTOCLOSE_MS 15000

#ifdef __cplusplus
}
#endif
