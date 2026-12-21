#include "screen_weatherdetails_logic.h"
#include "app_events.h"
#include "app_ui_lock.h"
#include "svc_store.h"
#include "ui.h"
#include "weather_table.h"
#include "esp_log.h"
#include <string.h>

LV_FONT_DECLARE(lv_font_montserrat_14_cyrillic);
LV_FONT_DECLARE(lv_font_montserrat_26_cyrillic);

static const char *TAG = "SCREEN_WDETAILS";

// ---------------------------------------------------------------------------
// «Прогноз» (ТЗ п. 4.3): локация (14) y=14, «Прогноз» (26) y=26, таблица 4x5 одним объектом с y=54.
// Нет данных - тот же текст, что на экране «Погода сейчас».
// ---------------------------------------------------------------------------
#define W_LABEL   258
#define Y_LOC     12       // ТЗ: 14; на 2 px выше, чтобы выносные элементы «Прогноза» (26) не касались локации
#define Y_TITLE   26
#define Y_TABLE   54

static lv_obj_t *lbl_loc, *lbl_title, *lbl_nodata, *lbl_hint, *table;
static char s_loc_prev[44];
static bool s_has_data, s_has_data_valid;
static app_evt_sub_t s_sub_weather;

static lv_obj_t *make_label(const lv_font_t *font, uint32_t color)
{
    lv_obj_t *l = lv_label_create(ui_ScreenWeatherDetails);
    lv_obj_set_style_text_font(l, font, LV_PART_MAIN);
    lv_obj_set_style_text_color(l, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_label_set_text_static(l, "");
    return l;
}

static void build_ui(void)
{
    UI_APPLY_SCREEN_BG(ui_ScreenWeatherDetails);
    s_loc_prev[0] = '\0';
    s_has_data_valid = false;

    lbl_loc = make_label(&lv_font_montserrat_14_cyrillic, UI_COLOR_TEXT_SECONDARY);
    lv_obj_set_size(lbl_loc, W_LABEL, lv_font_get_line_height(&lv_font_montserrat_14_cyrillic));
    lv_label_set_long_mode(lbl_loc, LV_LABEL_LONG_DOT);
    lv_obj_align(lbl_loc, LV_ALIGN_TOP_MID, 0, Y_LOC);

    lbl_title = make_label(&lv_font_montserrat_26_cyrillic, UI_COLOR_TEXT_PRIMARY);
    lv_label_set_text_static(lbl_title, "Прогноз");
    lv_obj_align(lbl_title, LV_ALIGN_TOP_MID, 0, Y_TITLE);

    table = weather_table_create(ui_ScreenWeatherDetails);
    lv_obj_align(table, LV_ALIGN_TOP_LEFT, 0, Y_TABLE);

    const int32_t h26 = lv_font_get_line_height(&lv_font_montserrat_26_cyrillic);
    lbl_nodata = make_label(&lv_font_montserrat_26_cyrillic, UI_COLOR_TEXT_PRIMARY);
    lv_obj_set_width(lbl_nodata, W_LABEL);
    lv_label_set_text_static(lbl_nodata, "Нет данных");
    lv_obj_align(lbl_nodata, LV_ALIGN_TOP_MID, 0, 190);

    lbl_hint = make_label(&lv_font_montserrat_14_cyrillic, UI_COLOR_TEXT_SECONDARY);
    lv_obj_set_width(lbl_hint, W_LABEL);
    lv_label_set_long_mode(lbl_hint, LV_LABEL_LONG_WRAP);
    lv_label_set_text_static(lbl_hint, "Укажите локацию и ключ API в приложении");
    lv_obj_align(lbl_hint, LV_ALIGN_TOP_MID, 0, 190 + h26 + 8);
}

static void show_data(bool has)
{
    if (s_has_data_valid && s_has_data == has) return;
    s_has_data = has;
    s_has_data_valid = true;
    lv_obj_set_flag(lbl_loc, LV_OBJ_FLAG_HIDDEN, !has);
    lv_obj_set_flag(lbl_title, LV_OBJ_FLAG_HIDDEN, !has);
    lv_obj_set_flag(table, LV_OBJ_FLAG_HIDDEN, !has);
    lv_obj_set_flag(lbl_nodata, LV_OBJ_FLAG_HIDDEN, has);
    lv_obj_set_flag(lbl_hint, LV_OBJ_FLAG_HIDDEN, has);
}

static void refresh(void)
{
    static weather_report_t r;                    // 128 байт: не в стек обработчика событий
    if (!store_get_weather_report(&r)) {
        weather_table_set(table, NULL);
        show_data(false);
        return;
    }
    show_data(true);
    if (strcmp(s_loc_prev, r.loc) != 0) {
        strlcpy(s_loc_prev, r.loc, sizeof(s_loc_prev));
        lv_label_set_text(lbl_loc, s_loc_prev);
    }
    weather_table_set(table, &r);                 // перерисует, только если изменилось
}

static void weather_event_handler(void *arg, esp_event_base_t base, int32_t id, void *event_data)
{
    (void)arg; (void)base; (void)id; (void)event_data;
    if (!app_ui_lock(100)) return;
    if (ui_ScreenWeatherDetails != NULL && table != NULL) refresh();
    app_ui_unlock();
}

static void logic_init(void)
{
    build_ui();
    refresh();
    app_evt_subscribe(&s_sub_weather, EVT_STORE_WEATHER_UPDATED, weather_event_handler, NULL);
    ESP_LOGI(TAG, "ScreenWeatherDetails initialized");
}

static void logic_deinit(void)
{
    app_evt_unsubscribe(&s_sub_weather);
    lbl_loc = lbl_title = lbl_nodata = lbl_hint = table = NULL;
}

lv_obj_t *screen_weatherdetails_create(void)
{
    ui_ScreenWeatherDetails_screen_init();
    logic_init();
    return ui_ScreenWeatherDetails;
}

void screen_weatherdetails_destroy(lv_obj_t *scr)
{
    (void)scr;
    logic_deinit();
    ui_ScreenWeatherDetails_screen_destroy();
}
