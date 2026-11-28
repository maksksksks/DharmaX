#include "screen_sys_logic.h"
#include "ui.h"
#include "app_events.h"
#include "app_ui_lock.h"
#include "svc_store.h"
#include <string.h>
#include "esp_event.h"
#include "esp_log.h"
#include <stdio.h>

static const char *TAG = "SCREEN_SYS";

static lv_obj_t *lbl_signal;
static lv_obj_t *lbl_battery;
static lv_obj_t *lbl_carrier;
static lv_obj_t *lbl_connection_state;
static app_evt_sub_t s_sub_link, s_sub_rssi, s_sub_status;

static void build_ui(void)
{
    UI_APPLY_SCREEN_BG(ui_ScreenSys);
    lv_obj_set_style_text_color(ui_Label17, lv_color_hex(UI_COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_y(ui_Label17, -170);

    lbl_connection_state = lv_label_create(ui_ScreenSys);
    lv_label_set_text(lbl_connection_state, LV_SYMBOL_CLOSE " Not connected");
    lv_obj_set_align(lbl_connection_state, LV_ALIGN_CENTER);
    lv_obj_set_y(lbl_connection_state, -100);
    lv_obj_set_style_text_color(lbl_connection_state, lv_color_hex(UI_COLOR_TEXT_SECONDARY), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl_connection_state, &lv_font_montserrat_20, LV_PART_MAIN);   // было _14

    lv_obj_t *card = lv_obj_create(ui_ScreenSys);
    lv_obj_remove_style_all(card);
    lv_obj_set_size(card, lv_pct(80), 150);                                                    // было 140
    lv_obj_set_align(card, LV_ALIGN_CENTER);
    lv_obj_set_y(card, 20);
    lv_obj_set_style_radius(card, 14, LV_PART_MAIN);
    lv_obj_set_style_bg_color(card, lv_color_hex(UI_COLOR_SURFACE_DIM), LV_PART_MAIN);          // было UI_COLOR_SURFACE
    lv_obj_set_style_bg_opa(card, 255, LV_PART_MAIN);
    lv_obj_set_style_border_width(card, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(card, lv_color_hex(UI_COLOR_BORDER), LV_PART_MAIN);
    lv_obj_set_style_pad_all(card, 16, LV_PART_MAIN);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    lbl_signal = lv_label_create(card);
    lv_label_set_text(lbl_signal, LV_SYMBOL_WIFI " Signal: --");
    lv_obj_set_style_text_color(lbl_signal, lv_color_hex(UI_COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl_signal, &lv_font_montserrat_20, LV_PART_MAIN);   // было _14

    lbl_battery = lv_label_create(card);
    lv_label_set_text(lbl_battery, LV_SYMBOL_BATTERY_FULL " Battery: --");
    lv_obj_set_style_text_color(lbl_battery, lv_color_hex(UI_COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl_battery, &lv_font_montserrat_20, LV_PART_MAIN);  // было _14

    lbl_carrier = lv_label_create(card);
    lv_label_set_text(lbl_carrier, LV_SYMBOL_CALL " Carrier: --");
    lv_obj_set_style_text_color(lbl_carrier, lv_color_hex(UI_COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl_carrier, &lv_font_montserrat_20, LV_PART_MAIN);  // было _14
}

// Перерисовка из хранилища: связь, RSSI и последний статус телефона. Данные не
// теряются, пока экрана нет, поэтому после create() картинка сразу актуальна.
static void render(void)
{
    char buf[40];
    int8_t rssi;
    phone_status_data_t ps;
    const bool link = store_get_link();

    if (link) {
        if (store_get_rssi(&rssi)) snprintf(buf, sizeof(buf), LV_SYMBOL_OK " Connected  %d dBm", rssi);
        else snprintf(buf, sizeof(buf), LV_SYMBOL_OK " Connected");
        lv_label_set_text(lbl_connection_state, buf);
    } else {
        lv_label_set_text(lbl_connection_state, LV_SYMBOL_CLOSE " Not connected");
    }
    lv_obj_set_style_text_color(lbl_connection_state,
                                lv_color_hex(link ? UI_COLOR_ACCENT : UI_COLOR_TEXT_SECONDARY), LV_PART_MAIN);

    if (!store_get_phone_status(&ps)) {
        memset(&ps, 0, sizeof(ps));
        ps.signal_percent = -1;
        ps.battery_percent = -1;
    }

    if (ps.signal_percent >= 0) snprintf(buf, sizeof(buf), LV_SYMBOL_WIFI " Signal: %d%%", ps.signal_percent);
    else snprintf(buf, sizeof(buf), LV_SYMBOL_WIFI " Signal: --");
    lv_label_set_text(lbl_signal, buf);

    if (ps.battery_percent >= 0) {
        snprintf(buf, sizeof(buf), "%s Battery: %d%%%s",
                 ps.charging ? LV_SYMBOL_CHARGE : LV_SYMBOL_BATTERY_FULL,
                 ps.battery_percent, ps.charging ? " (charging)" : "");
    } else {
        snprintf(buf, sizeof(buf), LV_SYMBOL_BATTERY_FULL " Battery: --");
    }
    lv_label_set_text(lbl_battery, buf);

    snprintf(buf, sizeof(buf), LV_SYMBOL_CALL " Carrier: %s", ps.carrier[0] ? ps.carrier : "--");
    lv_label_set_text(lbl_carrier, buf);
}

static void store_event_handler(void *arg, esp_event_base_t base, int32_t id, void *event_data)
{
    (void)arg; (void)base; (void)id; (void)event_data;
    if (!app_ui_lock(100)) return;        // таймаут обязателен, см. app_ui_lock.h
    if (lbl_connection_state != NULL) render();
    app_ui_unlock();
}

static void logic_init(void)
{
    build_ui();
    app_evt_subscribe(&s_sub_link, EVT_STORE_LINK_UPDATED, store_event_handler, NULL);
    app_evt_subscribe(&s_sub_rssi, EVT_STORE_RSSI_UPDATED, store_event_handler, NULL);
    app_evt_subscribe(&s_sub_status, EVT_STORE_PHONE_STATUS_UPDATED, store_event_handler, NULL);
    render();
    ESP_LOGI(TAG, "Sys (phone status) screen logic initialized");
}

static void logic_deinit(void)
{
    app_evt_unsubscribe(&s_sub_link);
    app_evt_unsubscribe(&s_sub_rssi);
    app_evt_unsubscribe(&s_sub_status);
    lbl_signal = lbl_battery = lbl_carrier = lbl_connection_state = NULL;
}

lv_obj_t *screen_sys_create(void)
{
    ui_ScreenSys_screen_init();
    logic_init();
    return ui_ScreenSys;
}

void screen_sys_destroy(lv_obj_t *scr)
{
    (void)scr;                        // экран - синглтон, его указатель лежит в ui_ScreenSys
    logic_deinit();                   // 1) подписки  2) таймеры  3) указатели на виджеты
    ui_ScreenSys_screen_destroy();     // lv_obj_del + обнуление глобальных ui_*
}
