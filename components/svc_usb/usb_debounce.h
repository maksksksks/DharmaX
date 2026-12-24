#pragma once

#include <stdbool.h>
#include <stdint.h>

/**
 * Антидребезг сигнала «кабель подключён» (ТЗ п. 5.1): изменение уровня считается настоящим, если новый уровень
 * держится не меньше USB_DEBOUNCE_MS между двумя замерами. Чистая логика без ESP-IDF - тестируется на хосте.
 *
 * Использование: опрос раз в 1 с вызывает usb_debounce_feed(); если после вызова usb_debounce_pending() == true,
 * надо сделать ещё один замер через USB_DEBOUNCE_MS (одноразовый таймер) и снова вызвать feed().
 */
#define USB_DEBOUNCE_MS 300

typedef enum { USB_DEB_NONE = 0, USB_DEB_PLUGGED, USB_DEB_UNPLUGGED } usb_deb_event_t;

typedef struct {
    bool stable;            // подтверждённое состояние (по умолчанию - не подключён)
    bool has_candidate;     // уровень отличается от stable и ждёт подтверждения
    uint32_t cand_since_ms; // когда кандидат был замечен впервые
} usb_debounce_t;

void usb_debounce_init(usb_debounce_t *d, bool initial);
usb_deb_event_t usb_debounce_feed(usb_debounce_t *d, bool level, uint32_t now_ms);
bool usb_debounce_pending(const usb_debounce_t *d);
