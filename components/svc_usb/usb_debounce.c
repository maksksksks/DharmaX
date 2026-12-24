#include "usb_debounce.h"

void usb_debounce_init(usb_debounce_t *d, bool initial)
{
    d->stable = initial;
    d->has_candidate = false;
    d->cand_since_ms = 0;
}

usb_deb_event_t usb_debounce_feed(usb_debounce_t *d, bool level, uint32_t now_ms)
{
    if (level == d->stable) {                 // вернулся к подтверждённому уровню: дребезг, кандидат отброшен
        d->has_candidate = false;
        return USB_DEB_NONE;
    }
    if (!d->has_candidate) {                  // первое замечание отличия - ждём подтверждения
        d->has_candidate = true;
        d->cand_since_ms = now_ms;
        return USB_DEB_NONE;
    }
    if ((uint32_t)(now_ms - d->cand_since_ms) < USB_DEBOUNCE_MS) return USB_DEB_NONE;   // беззнаковая разность: тик может переполниться

    d->stable = level;
    d->has_candidate = false;
    return level ? USB_DEB_PLUGGED : USB_DEB_UNPLUGGED;
}

bool usb_debounce_pending(const usb_debounce_t *d)
{
    return d->has_candidate;
}
