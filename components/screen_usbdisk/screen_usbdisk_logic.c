#include "screen_usbdisk_logic.h"

#include <stdio.h>
#include <string.h>

#include "app_events.h"
#include "app_nav.h"
#include "app_ui_lock.h"
#include "esp_log.h"
#include "svc_usb.h"
#include "ui_theme.h"

LV_FONT_DECLARE(lv_font_montserrat_14_cyrillic);
LV_FONT_DECLARE(lv_font_montserrat_26_cyrillic);

static const char *TAG = "SCREEN_USBDISK";

static lv_obj_t *s_scr, *s_status, *s_info, *s_btn, *s_btn_lbl;
static app_evt_sub_t s_sub;
static svc_usb_msc_state_t s_state = SVC_USB_MSC_IDLE;
static bool s_state_known;                       // состояние уже сообщено событием (до этого экран показывает «Подготовка»)

// Ограничения режима (ТЗ п. 5.3): объясняем на самом экране
#if SVC_USB_RESTART_AFTER_MSC
#define INFO_TAIL "\nПосле отключения часы перезагрузятся."
#else
#define INFO_TAIL ""
#endif
static const char *const INFO_TEXT =
    "Карта microSD доступна только компьютеру: файлы и плеер на часах не работают.\n"
    "Монитор (idf.py monitor) через этот кабель недоступен, для прошивки используйте BOOT."
    INFO_TAIL;

static void refresh(void)
{
    if (s_scr == NULL) return;
    const char *status = "Подготовка...";
    const char *btn = "Отключить";
    uint32_t btn_color = UI_COLOR_DANGER;
    switch (s_state_known ? s_state : SVC_USB_MSC_STARTING) {
    case SVC_USB_MSC_STARTING: status = "Подготовка..."; break;
    case SVC_USB_MSC_ACTIVE:   status = "USB-диск подключён"; break;
    case SVC_USB_MSC_STOPPING: status = "Отключение..."; break;
    case SVC_USB_MSC_FAILED:   status = "Не удалось запустить USB-диск"; btn = "Закрыть"; btn_color = UI_COLOR_SURFACE_ALT; break;
    case SVC_USB_MSC_IDLE:     status = "USB-диск отключён"; btn = "Закрыть"; btn_color = UI_COLOR_SURFACE_ALT; break;
    }
    lv_label_set_text_static(s_status, status);
    lv_label_set_text_static(s_btn_lbl, btn);
    lv_obj_set_style_bg_color(s_btn, lv_color_hex(btn_color), LV_PART_MAIN);
    lv_obj_set_style_text_color(s_btn_lbl, lv_color_hex(btn_color == UI_COLOR_SURFACE_ALT ? UI_COLOR_TEXT_PRIMARY : 0x000000), LV_PART_MAIN);
}

static void btn_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    const svc_usb_msc_state_t st = s_state_known ? s_state : SVC_USB_MSC_STARTING;
    if (st == SVC_USB_MSC_STOPPING) return;                          // уже отключаем
    svc_usb_disk_release();                                          // безопасно в любом состоянии
    if (st == SVC_USB_MSC_FAILED || st == SVC_USB_MSC_IDLE) nav_back_to_home();
}

static void msc_event_handler(void *arg, esp_event_base_t base, int32_t id, void *event_data)
{
    (void)arg; (void)base; (void)id;
    if (event_data == NULL) return;
    const svc_usb_msc_status_t st = *(const svc_usb_msc_status_t *)event_data;
    if (!app_ui_lock(200)) return;
    if (s_scr != NULL) {
        s_state = st.state;
        s_state_known = true;
        refresh();
        // Остановились без перезагрузки (SVC_USB_RESTART_AFTER_MSC = 0) - на домашний экран
        if (st.state == SVC_USB_MSC_IDLE) nav_back_to_home();
    }
    app_ui_unlock();
}

lv_obj_t *screen_usbdisk_create(void)
{
    s_scr = lv_obj_create(NULL);
    lv_obj_remove_flag(s_scr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(s_scr, lv_color_hex(0x000000), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_scr, LV_OPA_COVER, LV_PART_MAIN);

    lv_obj_t *title = lv_label_create(s_scr);
    lv_label_set_text_static(title, "USB-диск");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_26_cyrillic, LV_PART_MAIN);
    lv_obj_set_style_text_color(title, lv_color_hex(UI_COLOR_TEXT_SECONDARY), LV_PART_MAIN);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 24);

    s_status = lv_label_create(s_scr);
    lv_obj_set_width(s_status, 248);
    lv_label_set_long_mode(s_status, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(s_status, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_font(s_status, &lv_font_montserrat_26_cyrillic, LV_PART_MAIN);
    lv_obj_set_style_text_color(s_status, lv_color_hex(UI_COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_align(s_status, LV_ALIGN_TOP_MID, 0, 84);

    s_info = lv_label_create(s_scr);
    lv_obj_set_width(s_info, 248);
    lv_label_set_long_mode(s_info, LV_LABEL_LONG_WRAP);
    lv_label_set_text_static(s_info, INFO_TEXT);
    lv_obj_set_style_text_font(s_info, &lv_font_montserrat_14_cyrillic, LV_PART_MAIN);
    lv_obj_set_style_text_color(s_info, lv_color_hex(UI_COLOR_TEXT_SECONDARY), LV_PART_MAIN);
    lv_obj_align(s_info, LV_ALIGN_TOP_MID, 0, 176);

    s_btn = lv_button_create(s_scr);
    lv_obj_set_size(s_btn, 200, 72);
    lv_obj_set_style_radius(s_btn, 36, LV_PART_MAIN);
    lv_obj_align(s_btn, LV_ALIGN_BOTTOM_MID, 0, -24);
    lv_obj_add_event_cb(s_btn, btn_cb, LV_EVENT_CLICKED, NULL);
    s_btn_lbl = lv_label_create(s_btn);
    lv_obj_set_style_text_font(s_btn_lbl, &lv_font_montserrat_26_cyrillic, LV_PART_MAIN);
    lv_obj_center(s_btn_lbl);

    // Состояние на момент открытия (режим мог уже запуститься, пока строился экран)
    s_state = svc_usb_msc_get_state();
    s_state_known = (s_state != SVC_USB_MSC_IDLE);
    refresh();
    app_evt_subscribe(&s_sub, EVT_USB_MSC_STATE, msc_event_handler, NULL);
    ESP_LOGI(TAG, "экран USB-диска открыт");
    return s_scr;
}

void screen_usbdisk_destroy(lv_obj_t *scr)
{
    (void)scr;
    app_evt_unsubscribe(&s_sub);                 // 1) подписка (таймеров у экрана нет)
    if (s_scr) lv_obj_delete(s_scr);             // 2) сам экран
    s_scr = s_status = s_info = s_btn = s_btn_lbl = NULL;    // 3) указатели
    s_state_known = false;
}
