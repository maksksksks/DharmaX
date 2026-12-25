#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "sdkconfig.h"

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

// Какие режимы реализованы в прошивке.
//  - «USB-диск» появляется сам, когда в проект добавлен espressif/esp_tinyusb и в menuconfig включён
//    CONFIG_TINYUSB_MSC_ENABLED (см. docs/usb_mode.md); иначе меню показывает кнопку неактивной с подписью «не включено».
//  - «Только зарядка» требует проверки на плате (ток заряда) и пока выключена: кнопка скрыта (п. 5.2 ТЗ).
#ifdef CONFIG_TINYUSB_MSC_ENABLED
#define SVC_USB_MSC_IMPLEMENTED            1
#else
#define SVC_USB_MSC_IMPLEMENTED            0
#endif
#define SVC_USB_CHARGE_ONLY_IMPLEMENTED    0

// Перезагружать ли часы после выхода из режима «USB-диск» (п. 5.3.4 ТЗ). По умолчанию 0: после остановки TinyUSB
// внутренний USB-PHY возвращается USB-Serial/JTAG прямой записью в регистры (usb_serial_jtag_ll_phy_enable_external(false)),
// часы продолжают работать без перезагрузки. Если на плате возврат окажется нестабильным (ПК не видит «Espressif USB
// JTAG/serial» после отключения диска), поставьте 1 (можно флагом сборки -DSVC_USB_RESTART_AFTER_MSC=1).
#ifndef SVC_USB_RESTART_AFTER_MSC
#define SVC_USB_RESTART_AFTER_MSC          0
#endif

/** Данные события EVT_USB_PLUGGED. silent: подключение «старое» (перезагрузка после режима «USB-диск») - меню не показывать. */
typedef struct { bool silent; } svc_usb_plug_info_t;

/** Ход режима «USB-диск» (данные события EVT_USB_MSC_STATE). */
typedef enum {
    SVC_USB_MSC_IDLE = 0,
    SVC_USB_MSC_STARTING,
    SVC_USB_MSC_ACTIVE,
    SVC_USB_MSC_STOPPING,
    SVC_USB_MSC_FAILED,
} svc_usb_msc_state_t;
typedef struct { svc_usb_msc_state_t state; int32_t err; } svc_usb_msc_status_t;   // err - esp_err_t при FAILED

svc_usb_msc_state_t svc_usb_msc_get_state(void);

/** Кнопка «Отключить» (и закрытие экрана-заглушки): остановить режим «USB-диск». Безопасна в любом состоянии. */
void svc_usb_disk_release(void);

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
 * DISK: запускает режим «USB-диск» в фоне (ход - события EVT_USB_MSC_STATE); перед вызовом UI должен закрыть
 * экран SD и открыть экран-заглушку. Недоступные режимы: ESP_ERR_NOT_SUPPORTED (CFG_USB_MODE не меняется).
 */
esp_err_t svc_usb_select_mode(svc_usb_mode_t mode);

#ifdef __cplusplus
}
#endif
