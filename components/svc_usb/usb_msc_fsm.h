#pragma once

#include <stdbool.h>

/**
 * Конечный автомат режима «USB-диск» (ТЗ п. 5.3). Чистая логика без ESP-IDF: переходы вызываются из разных задач
 * (экран, esp_timer при отключении кабеля, рабочая задача), а сам автомат решает, что делать дальше - тестируется на хосте.
 *
 * Обязательное правило: пока идёт запуск (STARTING), выдернутый кабель или нажатая «Отключить» не прерывают его
 * посреди инициализации TinyUSB, а запоминаются и выполняются сразу после запуска.
 */
typedef enum {
    MSC_IDLE = 0,       // режим не включён
    MSC_STARTING,       // размонтирование FATFS, открытие карты, установка TinyUSB
    MSC_ACTIVE,         // карта видна компьютеру
    MSC_STOPPING,       // остановка TinyUSB, возврат карты
    MSC_FAILED,         // запуск не удался (причина - в журнале/событии), ждём закрытия экрана
} usb_msc_state_t;

typedef enum {
    MSC_ACT_NONE = 0,
    MSC_ACT_START,      // запустить рабочую задачу запуска
    MSC_ACT_STOP,       // запустить рабочую задачу остановки
} usb_msc_action_t;

typedef struct {
    usb_msc_state_t state;
    bool stop_pending;  // остановку попросили во время запуска
} usb_msc_fsm_t;

void usb_msc_fsm_init(usb_msc_fsm_t *f);

/** Выбор «USB-диск» в меню. Без карты - FAILED сразу. Повторный запрос вне IDLE игнорируется. */
usb_msc_action_t usb_msc_fsm_request_start(usb_msc_fsm_t *f, bool card_present);

/** Кнопка «Отключить» или кабель выдернули. */
usb_msc_action_t usb_msc_fsm_request_stop(usb_msc_fsm_t *f);

/** Рабочая задача запуска закончила (ok = успех). */
usb_msc_action_t usb_msc_fsm_start_done(usb_msc_fsm_t *f, bool ok);

/** Рабочая задача остановки закончила. */
void usb_msc_fsm_stop_done(usb_msc_fsm_t *f);
