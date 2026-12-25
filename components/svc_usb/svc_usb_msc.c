// Режим «USB-диск» (ТЗ п. 5.3): карту microSD целиком отдаём USB-хосту через esp_tinyusb (MSC).
// Платформенная часть работает только при CONFIG_TINYUSB_MSC_ENABLED; автомат переходов - usb_msc_fsm.c (тестируется на хосте).
#include <string.h>

#include "app_events.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_attr.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "sd_card_bsp.h"
#include "svc_usb.h"
#include "usb_msc_fsm.h"

#if SVC_USB_MSC_IMPLEMENTED
#include "hal/usb_serial_jtag_ll.h"
#include "svc_audio.h"
#include "tinyusb.h"
#include "tinyusb_default_config.h"
#include "tinyusb_msc.h"
#endif

static const char *TAG = "USB_MSC";

static usb_msc_fsm_t s_fsm;
static StaticSemaphore_t s_mtx_buf;
static SemaphoreHandle_t s_mtx = NULL;

// Метка «перезагрузились сами после режима USB-диск»: переживает программную перезагрузку
#define RESTART_MAGIC 0x4D534352u
static RTC_NOINIT_ATTR uint32_t s_restart_magic;

static void lock(void)   { xSemaphoreTake(s_mtx, portMAX_DELAY); }
static void unlock(void) { xSemaphoreGive(s_mtx); }

static svc_usb_msc_state_t to_public(usb_msc_state_t s)
{
    switch (s) {
    case MSC_STARTING: return SVC_USB_MSC_STARTING;
    case MSC_ACTIVE:   return SVC_USB_MSC_ACTIVE;
    case MSC_STOPPING: return SVC_USB_MSC_STOPPING;
    case MSC_FAILED:   return SVC_USB_MSC_FAILED;
    case MSC_IDLE:
    default:           return SVC_USB_MSC_IDLE;
    }
}

static void publish(usb_msc_state_t st, esp_err_t err)
{
    svc_usb_msc_status_t s = { .state = to_public(st), .err = err };
    esp_event_post(APP_EVENTS, EVT_USB_MSC_STATE, &s, sizeof(s), pdMS_TO_TICKS(100));
}

void svc_usb_msc_init(void)
{
    if (s_mtx == NULL) s_mtx = xSemaphoreCreateMutexStatic(&s_mtx_buf);
    usb_msc_fsm_init(&s_fsm);
}

bool svc_usb_msc_restarted_by_us(void)
{
    const bool r = (s_restart_magic == RESTART_MAGIC) && (esp_reset_reason() == ESP_RST_SW);
    s_restart_magic = 0;
    return r;
}

svc_usb_msc_state_t svc_usb_msc_get_state(void)
{
    if (s_mtx == NULL) return SVC_USB_MSC_IDLE;
    lock();
    const svc_usb_msc_state_t s = to_public(s_fsm.state);
    unlock();
    return s;
}

bool svc_usb_msc_is_active(void) { return svc_usb_msc_get_state() == SVC_USB_MSC_ACTIVE; }

// ---------------------------------------------------------------------------
// Платформенные действия
// ---------------------------------------------------------------------------
#if SVC_USB_MSC_IMPLEMENTED

#define LINK_GRACE_MS 3000     // шины нет дольше этого времени -> считаем, что кабель выдернут

static tinyusb_msc_storage_handle_t s_storage = NULL;
static volatile bool s_link_up = false;
static volatile uint32_t s_link_down_since_ms = 0;

static uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }

// Без VBUS-sense TinyUSB о выдернутом кабеле узнаёт только как «SUSPENDED» (пропали SOF-кадры)
static void tusb_event_cb(tinyusb_event_t *ev, void *arg)
{
    (void)arg;
    switch (ev->id) {
    case TINYUSB_EVENT_ATTACHED:
    case TINYUSB_EVENT_RESUMED:
        s_link_up = true;
        break;
    case TINYUSB_EVENT_DETACHED:
    case TINYUSB_EVENT_SUSPENDED:
        s_link_down_since_ms = now_ms();
        s_link_up = false;
        break;
    }
}

bool svc_usb_msc_link_present(void)
{
    return s_link_up || (uint32_t)(now_ms() - s_link_down_since_ms) < LINK_GRACE_MS;
}

static esp_err_t platform_start(void)
{
    svc_audio_stop();               // плеер читает карту: файлы закрыть до снятия FATFS

    // sd_card_raw_open() сам снимает FATFS часов (даже закреплённую в настройках) и отдаёт карту целиком хосту;
    // пока она у USB, сервис карты отказывает всем остальным (экран SD, плеер, настройки)
    sdmmc_card_t *card = NULL;
    esp_err_t err = sd_card_raw_open(&card);
    if (err != ESP_OK) { ESP_LOGE(TAG, "карта не открылась: %s", esp_err_to_name(err)); return err; }

    const tinyusb_msc_storage_config_t scfg = {
        .medium.card = card,
        .fat_fs = { .do_not_format = true },                    // карту без ФС не форматируем
        .mount_point = TINYUSB_MSC_STORAGE_MOUNT_USB,           // сразу отдать USB-хосту
    };
    err = tinyusb_msc_new_storage_sdmmc(&scfg, &s_storage);     // драйвер MSC ставится внутри
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "storage: %s", esp_err_to_name(err));
        sd_card_raw_close();
        return err;
    }

    s_link_up = true;
    s_link_down_since_ms = now_ms();
    const tinyusb_config_t tcfg = TINYUSB_DEFAULT_CONFIG(tusb_event_cb, NULL);   // дескрипторы по умолчанию
    err = tinyusb_driver_install(&tcfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "tinyusb_driver_install: %s", esp_err_to_name(err));
        tinyusb_msc_delete_storage(s_storage);
        s_storage = NULL;
        sd_card_raw_close();
        return err;
    }
    ESP_LOGI(TAG, "USB-диск активен");
    return ESP_OK;
}

// Вернуть внутренний USB-PHY блоку USB-Serial/JTAG (его забрал OTG для TinyUSB): после этого компьютер снова видит
// «Espressif USB JTAG/serial», а usb_serial_jtag_is_connected() снова работает. Без перезагрузки.
static void restore_usb_serial_jtag(void)
{
    usb_serial_jtag_ll_phy_enable_external(false);   // sw_usb_phy_sel = 0: PHY -> USB-Serial/JTAG
    usb_serial_jtag_ll_phy_enable_pad(true);
}

static void platform_stop(void)
{
    tinyusb_driver_uninstall();
#if !SVC_USB_RESTART_AFTER_MSC
    restore_usb_serial_jtag();                        // после перезагрузки PHY и так у USB-Serial/JTAG
#endif
    for (int i = 0; i < 20 && s_storage; i++) {                 // отложенные записи ещё могут сбрасываться на карту
        const esp_err_t err = tinyusb_msc_delete_storage(s_storage);
        if (err != ESP_ERR_INVALID_STATE) break;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    s_storage = NULL;
    sd_card_raw_close();
    ESP_LOGI(TAG, "USB-диск остановлен");
}

#else   // esp_tinyusb не подключён: режим недоступен, меню показывает «не включено»

bool svc_usb_msc_link_present(void) { return false; }
static esp_err_t platform_start(void) { return ESP_ERR_NOT_SUPPORTED; }
static void platform_stop(void) {}

#endif

// ---------------------------------------------------------------------------
// Рабочие задачи и запросы
// ---------------------------------------------------------------------------
static void finish_after_stop(void)
{
#if SVC_USB_RESTART_AFTER_MSC
    ESP_LOGI(TAG, "перезагрузка для возврата USB-Serial/JTAG");
    s_restart_magic = RESTART_MAGIC;
    vTaskDelay(pdMS_TO_TICKS(200));                             // дать уйти событию и журналу
    esp_restart();
#endif
}

static void worker(void *arg)
{
    const usb_msc_action_t act = (usb_msc_action_t)(intptr_t)arg;

    if (act == MSC_ACT_START) {
        const esp_err_t err = platform_start();
        lock();
        const usb_msc_action_t next = usb_msc_fsm_start_done(&s_fsm, err == ESP_OK);
        const usb_msc_state_t st = s_fsm.state;
        unlock();
        publish(st, err);
        if (next == MSC_ACT_STOP) {                             // «Отключить»/кабель пришли во время запуска
            platform_stop();
            lock(); usb_msc_fsm_stop_done(&s_fsm); const usb_msc_state_t s2 = s_fsm.state; unlock();
            publish(s2, ESP_OK);
            finish_after_stop();
        }
    } else if (act == MSC_ACT_STOP) {
        platform_stop();
        lock(); usb_msc_fsm_stop_done(&s_fsm); const usb_msc_state_t st = s_fsm.state; unlock();
        publish(st, ESP_OK);
        finish_after_stop();
    }
    vTaskDelete(NULL);
}

static void spawn(usb_msc_action_t act)
{
    if (xTaskCreate(worker, "usb_msc", 6144, (void *)(intptr_t)act, 5, NULL) != pdPASS) {
        ESP_LOGE(TAG, "не удалось создать задачу");
        lock();
        if (act == MSC_ACT_START) usb_msc_fsm_start_done(&s_fsm, false);
        else usb_msc_fsm_stop_done(&s_fsm);
        unlock();
    }
}

esp_err_t svc_usb_msc_request_start(void)
{
    if (!SVC_USB_MSC_IMPLEMENTED) return ESP_ERR_NOT_SUPPORTED;
    sd_card_info_t ci;
    const bool card_present = sd_card_get_info(&ci);

    lock();
    const usb_msc_action_t act = usb_msc_fsm_request_start(&s_fsm, card_present);
    const usb_msc_state_t st = s_fsm.state;
    unlock();

    publish(st, st == MSC_FAILED ? ESP_ERR_NOT_FOUND : ESP_OK);
    if (act == MSC_ACT_START) spawn(MSC_ACT_START);
    return ESP_OK;
}

void svc_usb_msc_request_stop(void)
{
    if (s_mtx == NULL) return;
    lock();
    const usb_msc_state_t before = s_fsm.state;
    const usb_msc_action_t act = usb_msc_fsm_request_stop(&s_fsm);
    const usb_msc_state_t st = s_fsm.state;
    unlock();

    if (act == MSC_ACT_STOP) {
        publish(st, ESP_OK);                                    // STOPPING
        spawn(MSC_ACT_STOP);
    } else if (before == MSC_FAILED && st == MSC_IDLE) {
        publish(st, ESP_OK);                                    // экран закрыли после неудачи
    }
}
