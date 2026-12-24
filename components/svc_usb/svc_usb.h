#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @file svc_usb.h
 * @brief Обнаружение USB-кабеля и выбор режима (ТЗ п. 5.1-5.2).
 *
 * Источник «кабель есть»: у платы нет подтверждённого сигнала VBUS (в репозитории нет драйвера PMIC), поэтому
 * по п. 5.1.2 ТЗ используется usb_serial_jtag_is_connected(): видно только подключение к компьютеру, а не просто
 * зарядку. Источник сменяется переопределением svc_usb_vbus_present() (слабый символ) - см. svc_usb.c.
 * Опрос - один esp_timer раз в 1 с (не LVGL), подтверждение изменения - одноразовый таймер на 300 мс.
 *
 * События APP_EVENTS: EVT_USB_PLUGGED / EVT_USB_UNPLUGGED.
 */

typedef enum {
    SVC_USB_MODE_COM = 0,      // USB-Serial/JTAG как сейчас, ничего не переключаем
    SVC_USB_MODE_DISK = 1,     // SD как съёмный диск (MSC), п. 5.3
    SVC_USB_MODE_CHARGE = 2,   // данные USB не используются, п. 5.4
} svc_usb_mode_t;

// Какие режимы реализованы в прошивке. MSC и «Только зарядка» требуют проверки на плате (схема, esp_tinyusb,
// ток заряда) и пока выключены: меню показывает «USB-диск» неактивной, а «Только зарядка» скрывает (п. 5.2 ТЗ).
#define SVC_USB_MSC_IMPLEMENTED            0
#define SVC_USB_CHARGE_ONLY_IMPLEMENTED    0

/** Запустить опрос. Вызывать после svc_config_init() и esp_event_loop_create_default(). */
esp_err_t svc_usb_init(void);

/** Подтверждённое состояние кабеля (после антидребезга). */
bool svc_usb_is_plugged(void);

/** Текущий (последний выбранный) режим; при новом подключении сбрасывается в COM до выбора в меню. */
svc_usb_mode_t svc_usb_get_mode(void);

/** Режим вообще доступен в этой прошивке (для «Только зарядка» - показывать ли кнопку). */
bool svc_usb_mode_implemented(svc_usb_mode_t mode);

/** NULL - режим можно выбрать; иначе короткая причина для подписи на кнопке («нет карты», «не включено»). */
const char *svc_usb_mode_blocked_reason(svc_usb_mode_t mode);

/**
 * Применить выбор из меню и записать его в CFG_USB_MODE. COM всегда успешен.
 * Остальные: ESP_ERR_NOT_SUPPORTED, пока режим не реализован (CFG_USB_MODE при этом не меняется).
 */
esp_err_t svc_usb_select_mode(svc_usb_mode_t mode);

#ifdef __cplusplus
}
#endif
