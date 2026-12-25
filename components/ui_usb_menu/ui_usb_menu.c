#include "ui_usb_menu.h"

#include "app_events.h"
#include <string.h>

#include "app_nav.h"
#include "app_ui_lock.h"
#include "esp_log.h"
#include "sd_card_bsp.h"
#include "svc_screen_sleep.h"
#include "svc_usb.h"
#include "svc_vibro.h"
#include "ui_theme.h"

LV_FONT_DECLARE(lv_font_montserrat_14_cyrillic);
LV_FONT_DECLARE(lv_font_montserrat_20_cyrillic);
LV_FONT_DECLARE(lv_font_montserrat_26_cyrillic);

static const char *TAG = "UI_USB";

// Геометрия (ТЗ п. 5.2): экран 280 x 456
#define BTN_W        248
#define BTN_H        96          // при трёх кнопках; при двух - на всю высоту
#define BTN_GAP      14
#define BTN_RADIUS   24
#define TITLE_X      16
// ТЗ: заголовок 26 cyrillic на y=20. «USB подключён» шрифтом 26 = 220 px, а вместе с «✕» 56 px и полями это
// 16 + 220 + 56 + 8 = 300 > 280, поэтому заголовок набран шрифтом 20 (170 px) и выровнен по центру «✕» по вертикали.
#define TITLE_Y      24
#define CLOSE_D      56
#define CLOSE_MARGIN 8
#define LIST_TOP     76          // ниже «✕» (8 + 56 = 64) с запасом
#define LIST_BOTTOM  16

static lv_obj_t *s_bg = NULL;
static lv_timer_t *s_autoclose = NULL;
static app_evt_sub_t s_sub_plug, s_sub_unplug;

typedef struct { svc_usb_mode_t mode; const char *text; } entry_t;
static const entry_t ENTRIES[] = {
    { SVC_USB_MODE_COM,    "COM (отладка)" },
    { SVC_USB_MODE_DISK,   "USB-диск" },
    { SVC_USB_MODE_CHARGE, "Только зарядка" },
};

// ---------------------------------------------------------------------------
// Выбор и закрытие
// ---------------------------------------------------------------------------
static void choose(svc_usb_mode_t mode)
{
    if (mode == SVC_USB_MODE_DISK) {
        // Никакого постоянного экрана: часы работают как обычно, пока карта у компьютера. Единственное, что закрываем, -
        // экран SD (карта у него уходит из-под ног); сервис карты после этого отказывает всем остальным.
        ui_usb_menu_hide();
        const char *cur = nav_current_id();
        if (cur != NULL && strcmp(cur, "sd") == 0) nav_back_to_home();
        const esp_err_t err = svc_usb_select_mode(mode);       // запуск в фоне; результат - вибрация (см. msc_event_handler)
        if (err != ESP_OK) ESP_LOGW(TAG, "USB-диск не запущен: %s", esp_err_to_name(err));
        return;
    }
    const esp_err_t err = svc_usb_select_mode(mode);
    if (err != ESP_OK) ESP_LOGW(TAG, "режим %d не применён: %s", (int)mode, esp_err_to_name(err));
    ui_usb_menu_hide();
}

static void btn_cb(lv_event_t *e)
{
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    choose((svc_usb_mode_t)(intptr_t)lv_event_get_user_data(e));
}

static void activity_cb(lv_event_t *e)
{
    (void)e;
    if (s_autoclose) lv_timer_reset(s_autoclose);       // любое касание меню сбрасывает 15 с бездействия
}

static void autoclose_cb(lv_timer_t *t)
{
    (void)t;
    choose(SVC_USB_MODE_COM);                           // безопасный вариант
}

// ---------------------------------------------------------------------------
// Построение
// ---------------------------------------------------------------------------
static lv_obj_t *make_button(lv_obj_t *parent, const entry_t *en, int32_t y, int32_t h, const char *reason, bool primary)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_set_size(btn, BTN_W, h);
    lv_obj_set_pos(btn, TITLE_X, y);
    lv_obj_set_style_radius(btn, BTN_RADIUS, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(btn, lv_color_hex(primary ? UI_COLOR_ACCENT : UI_COLOR_SURFACE), LV_PART_MAIN);
    lv_obj_set_style_bg_color(btn, lv_color_hex(UI_COLOR_ACCENT_DIM), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_remove_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(btn, activity_cb, LV_EVENT_PRESSED, NULL);

    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text_static(lbl, en->text);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_26_cyrillic, LV_PART_MAIN);
    lv_obj_set_style_text_color(lbl, lv_color_hex(primary ? 0x000000 : UI_COLOR_TEXT_PRIMARY), LV_PART_MAIN);

    if (reason != NULL) {                               // недоступно: приглушено, не нажимается, причина под названием
        lv_obj_remove_flag(btn, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_text_opa(lbl, LV_OPA_60, LV_PART_MAIN);
        lv_obj_align(lbl, LV_ALIGN_CENTER, 0, -12);
        lv_obj_t *sub = lv_label_create(btn);
        lv_label_set_text_static(sub, reason);
        lv_obj_set_style_text_font(sub, &lv_font_montserrat_14_cyrillic, LV_PART_MAIN);
        lv_obj_set_style_text_color(sub, lv_color_hex(UI_COLOR_TEXT_SECONDARY), LV_PART_MAIN);
        lv_obj_align(sub, LV_ALIGN_CENTER, 0, 18);
    } else {
        lv_obj_add_event_cb(btn, btn_cb, LV_EVENT_CLICKED, (void *)(intptr_t)en->mode);
        lv_obj_center(lbl);
    }
    return btn;
}

void ui_usb_menu_show(void)
{
    if (s_bg != NULL) return;                           // уже открыто

    // Родитель - lv_layer_top(): экран под меню может быть уничтожен навигатором, оверлей от него не зависит
    s_bg = lv_obj_create(lv_layer_top());
    lv_obj_remove_style_all(s_bg);
    lv_obj_set_size(s_bg, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(s_bg, lv_color_hex(0x000000), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_bg, LV_OPA_90, LV_PART_MAIN);
    lv_obj_add_flag(s_bg, LV_OBJ_FLAG_CLICKABLE);       // перехватывает касания: экран под меню не нажимается
    lv_obj_remove_flag(s_bg, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s_bg, activity_cb, LV_EVENT_PRESSED, NULL);

    lv_obj_t *title = lv_label_create(s_bg);
    lv_label_set_text_static(title, "USB подключён");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20_cyrillic, LV_PART_MAIN);
    lv_obj_set_style_text_color(title, lv_color_hex(UI_COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_pos(title, TITLE_X, TITLE_Y);

    // «✕» 56 x 56 в правом верхнем углу = «COM»; заголовок слева, поэтому они не пересекаются
    lv_obj_t *close = lv_button_create(s_bg);
    lv_obj_remove_style_all(close);
    lv_obj_set_size(close, CLOSE_D, CLOSE_D);
    lv_obj_align(close, LV_ALIGN_TOP_RIGHT, -CLOSE_MARGIN, CLOSE_MARGIN);
    lv_obj_set_style_radius(close, CLOSE_D / 2, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(close, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(close, lv_color_hex(UI_COLOR_SURFACE_ALT), LV_PART_MAIN);
    lv_obj_set_style_bg_color(close, lv_color_hex(UI_COLOR_ACCENT_DIM), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_add_event_cb(close, btn_cb, LV_EVENT_CLICKED, (void *)(intptr_t)SVC_USB_MODE_COM);
    lv_obj_add_event_cb(close, activity_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_t *x = lv_label_create(close);
    lv_label_set_text_static(x, LV_SYMBOL_CLOSE);
    lv_obj_set_style_text_font(x, &lv_font_montserrat_30, LV_PART_MAIN);
    lv_obj_set_style_text_color(x, lv_color_hex(UI_COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_center(x);

    // Список режимов: не реализованные скрываются (п. 5.2 ТЗ про «Только зарядку»), недоступные - неактивны с причиной
    const entry_t *shown[3];
    int n = 0;
    for (unsigned i = 0; i < sizeof(ENTRIES) / sizeof(ENTRIES[0]); i++) {
        if (ENTRIES[i].mode == SVC_USB_MODE_CHARGE && !svc_usb_mode_implemented(SVC_USB_MODE_CHARGE)) continue;
        shown[n++] = &ENTRIES[i];
    }
    const int32_t avail = 456 - LIST_TOP - LIST_BOTTOM;
    const int32_t h = (n == 3) ? BTN_H : (avail - (n - 1) * BTN_GAP) / n;       // две кнопки - на всю высоту
    int32_t y = LIST_TOP;
    for (int i = 0; i < n; i++) {
        const char *reason = shown[i]->mode == SVC_USB_MODE_COM ? NULL : svc_usb_mode_blocked_reason(shown[i]->mode);
        make_button(s_bg, shown[i], y, h, reason, shown[i]->mode == SVC_USB_MODE_COM);
        y += h + BTN_GAP;
    }

    s_autoclose = lv_timer_create(autoclose_cb, UI_USB_MENU_AUTOCLOSE_MS, NULL);
    lv_timer_set_repeat_count(s_autoclose, 1);
    ESP_LOGI(TAG, "меню USB открыто");
}

void ui_usb_menu_hide(void)
{
    if (s_autoclose) { lv_timer_delete(s_autoclose); s_autoclose = NULL; }
    if (s_bg) { lv_obj_delete(s_bg); s_bg = NULL; }
}

bool ui_usb_menu_is_open(void) { return s_bg != NULL; }

// ---------------------------------------------------------------------------
// События
// ---------------------------------------------------------------------------
static void usb_event_handler(void *arg, esp_event_base_t base, int32_t id, void *event_data)
{
    (void)arg; (void)base;

    // Подключение, оставшееся после нашей же перезагрузки (выход из режима «USB-диск»): меню не показываем
    if (id == EVT_USB_PLUGGED && event_data != NULL && ((const svc_usb_plug_info_t *)event_data)->silent) return;

    // Тяжёлое и блокирующее - ДО блокировки LVGL: карта на экране «Система»/в меню не смонтирована (её монтирует только
    // экран SD), поэтому проверяем её здесь, в задаче событий, а не под блокировкой.
    if (id == EVT_USB_PLUGGED) sd_card_probe(NULL);

    if (!app_ui_lock(500)) {
        ESP_LOGW(TAG, "не удалось взять блокировку LVGL");
        return;
    }
    if (id == EVT_USB_PLUGGED) {
        // Выход из AOD/сна - это nav_pop() и работа с LVGL-объектами: вызывать можно только под блокировкой LVGL.
        // Раньше будили экран до блокировки, из задачи событий - переход из AOD шёл без неё, и меню не появлялось.
        svc_screen_sleep_wake_up();
        ui_usb_menu_show();
    } else if (id == EVT_USB_UNPLUGGED) {
        ui_usb_menu_hide();
    }
    app_ui_unlock();
}

// Отклик на ход режима «USB-диск» без экрана: одна короткая вибрация - готово, две - не удалось.
static app_evt_sub_t s_sub_msc;

static void msc_event_handler(void *arg, esp_event_base_t base, int32_t id, void *event_data)
{
    (void)arg; (void)base; (void)id;
    if (event_data == NULL) return;
    const svc_usb_msc_status_t st = *(const svc_usb_msc_status_t *)event_data;
    if (st.state == SVC_USB_MSC_ACTIVE) svc_vibro_send_event(VIBRATION_EVENT_SINGLE_SHORT, LEVEL_MEDIUM, DURATION_DEFAULT);
    else if (st.state == SVC_USB_MSC_FAILED) svc_vibro_send_event(VIBRATION_EVENT_DOUBLE_SHORT, LEVEL_HIGH, DURATION_DEFAULT);
}

void ui_usb_menu_init(void)
{
    app_evt_subscribe(&s_sub_msc, EVT_USB_MSC_STATE, msc_event_handler, NULL);
    app_evt_subscribe(&s_sub_plug, EVT_USB_PLUGGED, usb_event_handler, NULL);
    app_evt_subscribe(&s_sub_unplug, EVT_USB_UNPLUGGED, usb_event_handler, NULL);
}
