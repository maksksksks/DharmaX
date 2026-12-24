#include "svc_usb.h"

#include "app_events.h"
#include "driver/usb_serial_jtag.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "sd_card_bsp.h"
#include "svc_config.h"
#include "usb_debounce.h"
#include "usb_msc_fsm.h"

// svc_usb_msc.c
void svc_usb_msc_init(void);
esp_err_t svc_usb_msc_request_start(void);
void svc_usb_msc_request_stop(void);
bool svc_usb_msc_is_active(void);
bool svc_usb_msc_link_present(void);
bool svc_usb_msc_restarted_by_us(void);

static const char *TAG = "SVC_USB";

#define POLL_PERIOD_US (1000 * 1000)       // опрос 1 с (п. 5.1.3)

static esp_timer_handle_t s_poll_timer = NULL;
static esp_timer_handle_t s_recheck_timer = NULL;
static usb_debounce_t s_deb;
static volatile bool s_plugged = false;
static volatile svc_usb_mode_t s_mode = SVC_USB_MODE_COM;
static bool s_first_plug_silent = false;      // после перезагрузки из режима «USB-диск» меню при том же кабеле не показываем

/**
 * Есть ли кабель. Слабый символ: если по схеме платы найдётся VBUS-sense (GPIO/PMIC AXP2101), достаточно переопределить
 * эту функцию в другом файле - остальной код менять не придётся.
 * Вариант по умолчанию (п. 5.1.2): usb_serial_jtag_is_connected() - видит только подключение к ПК.
 */
__attribute__((weak)) bool svc_usb_vbus_present(void)
{
    // В режиме «USB-диск» USB-PHY занят TinyUSB, usb_serial_jtag_is_connected() там не работает: о кабеле судим
    // по событиям TinyUSB (пока шины нет дольше 3 с - кабель выдернут или ПК уснул)
    if (svc_usb_msc_is_active()) return svc_usb_msc_link_present();
    return usb_serial_jtag_is_connected();
}

static uint32_t now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static void sample(void)
{
    const usb_deb_event_t ev = usb_debounce_feed(&s_deb, svc_usb_vbus_present(), now_ms());
    if (ev == USB_DEB_PLUGGED) {
        s_plugged = true;
        s_mode = SVC_USB_MODE_COM;           // при каждом новом подключении меню показывается заново, выбор не применяется молча
        ESP_LOGI(TAG, "USB подключён");
        svc_usb_plug_info_t info = { .silent = s_first_plug_silent };
        s_first_plug_silent = false;
        esp_event_post(APP_EVENTS, EVT_USB_PLUGGED, &info, sizeof(info), pdMS_TO_TICKS(100));
    } else if (ev == USB_DEB_UNPLUGGED) {
        s_plugged = false;
        s_mode = SVC_USB_MODE_COM;
        ESP_LOGI(TAG, "USB отключён");
        esp_event_post(APP_EVENTS, EVT_USB_UNPLUGGED, NULL, 0, pdMS_TO_TICKS(100));
        svc_usb_msc_request_stop();                 // кабель выдернули в режиме «USB-диск» - остановить его
    }
    // Изменение замечено, но ещё не подтверждено: один повторный замер через 300 мс
    if (usb_debounce_pending(&s_deb) && s_recheck_timer) {
        esp_timer_stop(s_recheck_timer);
        esp_timer_start_once(s_recheck_timer, USB_DEBOUNCE_MS * 1000ULL);
    }
}

static void poll_cb(void *arg)    { (void)arg; sample(); }
static void recheck_cb(void *arg) { (void)arg; sample(); }

esp_err_t svc_usb_init(void)
{
    if (s_poll_timer) return ESP_OK;
    usb_debounce_init(&s_deb, false);
    svc_usb_msc_init();
    s_first_plug_silent = svc_usb_msc_restarted_by_us();

    const esp_timer_create_args_t poll = { .callback = poll_cb, .name = "usb_poll" };
    const esp_timer_create_args_t recheck = { .callback = recheck_cb, .name = "usb_recheck" };
    esp_err_t err = esp_timer_create(&poll, &s_poll_timer);
    if (err != ESP_OK) return err;
    err = esp_timer_create(&recheck, &s_recheck_timer);
    if (err != ESP_OK) return err;
    err = esp_timer_start_periodic(s_poll_timer, POLL_PERIOD_US);
    if (err == ESP_OK) ESP_LOGI(TAG, "опрос USB раз в 1 с, антидребезг %d мс", USB_DEBOUNCE_MS);
    return err;
}

bool svc_usb_is_plugged(void) { return s_plugged; }
svc_usb_mode_t svc_usb_get_mode(void) { return s_mode; }
void svc_usb_disk_release(void) { svc_usb_msc_request_stop(); }

bool svc_usb_mode_implemented(svc_usb_mode_t mode)
{
    switch (mode) {
    case SVC_USB_MODE_COM:    return true;
    case SVC_USB_MODE_DISK:   return SVC_USB_MSC_IMPLEMENTED != 0;
    case SVC_USB_MODE_CHARGE: return SVC_USB_CHARGE_ONLY_IMPLEMENTED != 0;
    }
    return false;
}

const char *svc_usb_mode_blocked_reason(svc_usb_mode_t mode)
{
    if (mode == SVC_USB_MODE_DISK) {
        sd_card_info_t ci;
        if (!sd_card_get_info(&ci)) return "нет карты";        // смонтированная карта или результат последней проверки
        if (!svc_usb_mode_implemented(mode)) return "не включено";
    } else if (!svc_usb_mode_implemented(mode)) {
        return "не включено";
    }
    return NULL;
}

esp_err_t svc_usb_select_mode(svc_usb_mode_t mode)
{
    if (mode != SVC_USB_MODE_COM && svc_usb_mode_blocked_reason(mode) != NULL) return ESP_ERR_NOT_SUPPORTED;
    if (mode == SVC_USB_MODE_DISK) {
        const esp_err_t err = svc_usb_msc_request_start();      // асинхронно; результат - EVT_USB_MSC_STATE
        if (err != ESP_OK) return err;
    }
    s_mode = mode;
    svc_config_set_u8(CFG_USB_MODE, (uint8_t)mode);
    return ESP_OK;
}
