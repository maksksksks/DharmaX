#include "usb_msc_fsm.h"

void usb_msc_fsm_init(usb_msc_fsm_t *f)
{
    f->state = MSC_IDLE;
    f->stop_pending = false;
}

usb_msc_action_t usb_msc_fsm_request_start(usb_msc_fsm_t *f, bool card_present)
{
    if (f->state != MSC_IDLE) return MSC_ACT_NONE;
    f->stop_pending = false;
    if (!card_present) {
        f->state = MSC_FAILED;
        return MSC_ACT_NONE;
    }
    f->state = MSC_STARTING;
    return MSC_ACT_START;
}

usb_msc_action_t usb_msc_fsm_request_stop(usb_msc_fsm_t *f)
{
    switch (f->state) {
    case MSC_ACTIVE:
        f->state = MSC_STOPPING;
        return MSC_ACT_STOP;
    case MSC_STARTING:                 // не прерываем запуск: выполним остановку, когда он закончится
        f->stop_pending = true;
        return MSC_ACT_NONE;
    case MSC_FAILED:                   // запуска не было, останавливать нечего
        f->state = MSC_IDLE;
        return MSC_ACT_NONE;
    case MSC_IDLE:
    case MSC_STOPPING:
    default:
        return MSC_ACT_NONE;
    }
}

usb_msc_action_t usb_msc_fsm_start_done(usb_msc_fsm_t *f, bool ok)
{
    if (f->state != MSC_STARTING) return MSC_ACT_NONE;
    if (!ok) {
        f->state = f->stop_pending ? MSC_IDLE : MSC_FAILED;
        f->stop_pending = false;
        return MSC_ACT_NONE;
    }
    if (f->stop_pending) {
        f->stop_pending = false;
        f->state = MSC_STOPPING;
        return MSC_ACT_STOP;
    }
    f->state = MSC_ACTIVE;
    return MSC_ACT_NONE;
}

void usb_msc_fsm_stop_done(usb_msc_fsm_t *f)
{
    if (f->state == MSC_STOPPING) f->state = MSC_IDLE;
}
