#include "screen_weather_logic.h"
#include "app_events.h"
#include "app_ui_lock.h"
#include "svc_store.h"
#include "ui.h"
#include "weather_text.h"
#include "esp_log.h"
#include <string.h>
#include <time.h>

LV_FONT_DECLARE(lv_font_montserrat_14_cyrillic);
LV_FONT_DECLARE(lv_font_montserrat_20_cyrillic);
LV_FONT_DECLARE(lv_font_montserrat_26_cyrillic);
LV_FONT_DECLARE(lv_font_montserrat_72_digits);

static const char *TAG = "SCREEN_WEATHER";

// ---------------------------------------------------------------------------
// «Погода сейчас» (ТЗ п. 4.2). Экран 280 x 456, все метки по центру X, ширина 92% (258 px).
// Динамических меток 12: локация, температура, «°C», условия, 5 значений, «обновлено», 2 для состояния
// «нет данных». Пять названий строк - статические. Меняются только тексты, которые изменились.
// ---------------------------------------------------------------------------
#define W_LABEL     258          // 92% от 280
#define Y_LOC       14
#define Y_TEMP      44
#define Y_COND      132
#define Y_ROW0      190
#define ROW_STEP    48
#define Y_UPDATED   436
#define NAME_X      11           // (280 - 258) / 2

enum { L_LOC, L_TEMP, L_UNIT, L_COND, L_FEELS, L_WIND, L_PRESS, L_CLOUD, L_PREC, L_UPDATED, L_NODATA, L_HINT, L_COUNT };
#define VAL_FIRST L_FEELS
#define VAL_COUNT 5

static const char *const ROW_NAMES[VAL_COUNT] = { "Ощущается", "Ветер", "Давление", "Облачность", "Осадки" };

static lv_obj_t *lbl[L_COUNT];
static lv_obj_t *lbl_names[VAL_COUNT];
static char s_prev[L_COUNT][44];                   // последний показанный текст (сравниваем перед set_text)
static bool s_prev_stale, s_prev_stale_valid;
static bool s_prev_has_data, s_prev_has_data_valid;
static app_evt_sub_t s_sub_weather;

static int32_t s_val_w[VAL_COUNT];                 // доступная ширина значения в каждой строке

// Ширина строки по публичному API шрифта (ASCII, кириллица 2 байта, °)
static int32_t text_width(const char *s, const lv_font_t *font)
{
    int32_t w = 0;
    while (*s) {
        uint32_t cp = (uint8_t)*s++;
        if (cp >= 0xE0 && s[0] && s[1]) { cp = ((cp & 0x0F) << 12) | (((uint8_t)s[0] & 0x3F) << 6) | ((uint8_t)s[1] & 0x3F); s += 2; }
        else if (cp >= 0xC0 && s[0])    { cp = ((cp & 0x1F) << 6) | ((uint8_t)s[0] & 0x3F); s += 1; }
        w += lv_font_get_glyph_width(font, cp, 0);
    }
    return w;
}

static lv_obj_t *make_label(const lv_font_t *font, uint32_t color, lv_text_align_t align)
{
    lv_obj_t *l = lv_label_create(ui_ScreenWeather);
    lv_obj_set_style_text_font(l, font, LV_PART_MAIN);
    lv_obj_set_style_text_color(l, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_text_align(l, align, LV_PART_MAIN);
    lv_label_set_text_static(l, "");
    return l;
}

static void set_text(int id, const char *text)
{
    if (strcmp(s_prev[id], text) == 0) return;
    strlcpy(s_prev[id], text, sizeof(s_prev[id]));
    lv_label_set_text(lbl[id], s_prev[id]);
    // Значение строки не влезает шрифтом 26 - берём 20 (редкий случай: «Дождь/снег, 50%»), а не усекаем точками
    if (id >= VAL_FIRST && id < VAL_FIRST + VAL_COUNT) {
        const bool fits = text_width(s_prev[id], &lv_font_montserrat_26_cyrillic) <= s_val_w[id - VAL_FIRST];
        lv_obj_set_style_text_font(lbl[id], fits ? &lv_font_montserrat_26_cyrillic : &lv_font_montserrat_20_cyrillic, LV_PART_MAIN);
    }
}

static void build_ui(void)
{
    UI_APPLY_SCREEN_BG(ui_ScreenWeather);
    memset(lbl, 0, sizeof(lbl));
    memset(s_prev, 0, sizeof(s_prev));
    s_prev_stale_valid = s_prev_has_data_valid = false;

    const int32_t h14 = lv_font_get_line_height(&lv_font_montserrat_14_cyrillic);
    const int32_t h26 = lv_font_get_line_height(&lv_font_montserrat_26_cyrillic);

    lbl[L_LOC] = make_label(&lv_font_montserrat_14_cyrillic, UI_COLOR_TEXT_SECONDARY, LV_TEXT_ALIGN_CENTER);
    lv_obj_set_size(lbl[L_LOC], W_LABEL, h14);                     // LONG_DOT требует фиксированного размера
    lv_label_set_long_mode(lbl[L_LOC], LV_LABEL_LONG_DOT);
    lv_obj_align(lbl[L_LOC], LV_ALIGN_TOP_MID, 0, Y_LOC);

    lbl[L_TEMP] = make_label(&lv_font_montserrat_72_digits, UI_COLOR_TEXT_PRIMARY, LV_TEXT_ALIGN_CENTER);
    lbl[L_UNIT] = make_label(&lv_font_montserrat_26_cyrillic, UI_COLOR_TEXT_PRIMARY, LV_TEXT_ALIGN_LEFT);
    lv_label_set_text_static(lbl[L_UNIT], "°C");

    lbl[L_COND] = make_label(&lv_font_montserrat_26_cyrillic, UI_COLOR_TEXT_PRIMARY, LV_TEXT_ALIGN_CENTER);
    lv_obj_set_size(lbl[L_COND], W_LABEL, h26);
    lv_label_set_long_mode(lbl[L_COND], LV_LABEL_LONG_DOT);
    lv_obj_align(lbl[L_COND], LV_ALIGN_TOP_MID, 0, Y_COND);

    for (int i = 0; i < VAL_COUNT; i++) {
        const int32_t y = Y_ROW0 + i * ROW_STEP;
        lbl_names[i] = make_label(&lv_font_montserrat_14_cyrillic, UI_COLOR_TEXT_SECONDARY, LV_TEXT_ALIGN_LEFT);
        lv_label_set_text_static(lbl_names[i], ROW_NAMES[i]);
        lv_obj_align(lbl_names[i], LV_ALIGN_TOP_LEFT, NAME_X, y + (h26 - h14) / 2 + 2);

        lbl[VAL_FIRST + i] = make_label(&lv_font_montserrat_26_cyrillic, UI_COLOR_TEXT_PRIMARY, LV_TEXT_ALIGN_RIGHT);
        // Ширина значения - всё, что осталось справа от названия строки (у «Осадки» больше, чем у «Облачность»)
        s_val_w[i] = W_LABEL - text_width(ROW_NAMES[i], &lv_font_montserrat_14_cyrillic) - 12;
        lv_obj_set_size(lbl[VAL_FIRST + i], s_val_w[i], h26);
        lv_label_set_long_mode(lbl[VAL_FIRST + i], LV_LABEL_LONG_DOT);
        lv_obj_align(lbl[VAL_FIRST + i], LV_ALIGN_TOP_RIGHT, -NAME_X, y);
    }

    lbl[L_UPDATED] = make_label(&lv_font_montserrat_14_cyrillic, UI_COLOR_TEXT_DISABLED, LV_TEXT_ALIGN_CENTER);
    lv_obj_set_size(lbl[L_UPDATED], W_LABEL, h14);
    lv_label_set_long_mode(lbl[L_UPDATED], LV_LABEL_LONG_DOT);
    lv_obj_align(lbl[L_UPDATED], LV_ALIGN_TOP_MID, 0, Y_UPDATED);

    lbl[L_NODATA] = make_label(&lv_font_montserrat_26_cyrillic, UI_COLOR_TEXT_PRIMARY, LV_TEXT_ALIGN_CENTER);
    lv_obj_set_width(lbl[L_NODATA], W_LABEL);
    lv_label_set_text_static(lbl[L_NODATA], "Нет данных");
    lv_obj_align(lbl[L_NODATA], LV_ALIGN_TOP_MID, 0, 190);

    lbl[L_HINT] = make_label(&lv_font_montserrat_14_cyrillic, UI_COLOR_TEXT_SECONDARY, LV_TEXT_ALIGN_CENTER);
    lv_obj_set_width(lbl[L_HINT], W_LABEL);
    lv_label_set_long_mode(lbl[L_HINT], LV_LABEL_LONG_WRAP);
    lv_label_set_text_static(lbl[L_HINT], "Укажите локацию и ключ API в приложении");
    lv_obj_align(lbl[L_HINT], LV_ALIGN_TOP_MID, 0, 190 + h26 + 8);
}

static void show_data(bool has)
{
    if (s_prev_has_data_valid && s_prev_has_data == has) return;
    s_prev_has_data = has;
    s_prev_has_data_valid = true;
    for (int i = 0; i < L_COUNT; i++) {
        if (i == L_NODATA || i == L_HINT) continue;
        lv_obj_set_flag(lbl[i], LV_OBJ_FLAG_HIDDEN, !has);
    }
    for (int i = 0; i < VAL_COUNT; i++) lv_obj_set_flag(lbl_names[i], LV_OBJ_FLAG_HIDDEN, !has);
    lv_obj_set_flag(lbl[L_NODATA], LV_OBJ_FLAG_HIDDEN, has);
    lv_obj_set_flag(lbl[L_HINT], LV_OBJ_FLAG_HIDDEN, has);
}

// Группа «температура + °C» центрируется как единое целое
static void place_temperature(void)
{
    lv_obj_update_layout(lbl[L_TEMP]);
    lv_obj_update_layout(lbl[L_UNIT]);
    const int32_t wt = lv_obj_get_width(lbl[L_TEMP]);
    const int32_t wu = lv_obj_get_width(lbl[L_UNIT]);
    lv_obj_align(lbl[L_TEMP], LV_ALIGN_TOP_MID, -(wu + 4) / 2, Y_TEMP);
    lv_obj_align_to(lbl[L_UNIT], lbl[L_TEMP], LV_ALIGN_OUT_RIGHT_TOP, 4, 6);
    (void)wt;
}

static void refresh(void)
{
    weather_report_t r;
    if (!store_get_weather_report(&r)) {
        show_data(false);
        return;
    }
    show_data(true);

    static weather_now_view_t v;                      // статический: не грузим стек обработчика событий
    weather_format_now(&r, time(NULL), &v);

    const bool temp_changed = strcmp(s_prev[L_TEMP], v.temp) != 0;
    set_text(L_LOC, v.loc);
    set_text(L_TEMP, v.temp);
    if (temp_changed) place_temperature();
    set_text(L_COND, v.cond);
    set_text(L_FEELS, v.feels);
    set_text(L_WIND, v.wind);
    set_text(L_PRESS, v.pressure);
    set_text(L_CLOUD, v.cloud);
    set_text(L_PREC, v.precip);
    set_text(L_UPDATED, v.updated);

    if (!s_prev_stale_valid || s_prev_stale != v.stale) {          // устарело: значения серым
        s_prev_stale = v.stale;
        s_prev_stale_valid = true;
        const uint32_t c = v.stale ? UI_COLOR_TEXT_DISABLED : UI_COLOR_TEXT_PRIMARY;
        const int ids[] = { L_TEMP, L_UNIT, L_COND, L_FEELS, L_WIND, L_PRESS, L_CLOUD, L_PREC };
        for (unsigned i = 0; i < sizeof(ids) / sizeof(ids[0]); i++)
            lv_obj_set_style_text_color(lbl[ids[i]], lv_color_hex(c), LV_PART_MAIN);
    }
}

static void weather_event_handler(void *arg, esp_event_base_t base, int32_t id, void *event_data)
{
    (void)arg; (void)base; (void)id; (void)event_data;
    if (!app_ui_lock(100)) return;                     // с таймаутом: destroy() ждёт завершения обработчика
    if (ui_ScreenWeather != NULL && lbl[L_LOC] != NULL) refresh();
    app_ui_unlock();
}

static void logic_init(void)
{
    build_ui();
    refresh();                                          // начальное чтение из store
    app_evt_subscribe(&s_sub_weather, EVT_STORE_WEATHER_UPDATED, weather_event_handler, NULL);
    ESP_LOGI(TAG, "ScreenWeather initialized");
}

static void logic_deinit(void)
{
    app_evt_unsubscribe(&s_sub_weather);               // 1) подписка
    memset(lbl, 0, sizeof(lbl));                        // 3) указатели на виджеты (таймеров у экрана нет)
    memset(lbl_names, 0, sizeof(lbl_names));
}

lv_obj_t *screen_weather_create(void)
{
    ui_ScreenWeather_screen_init();
    logic_init();
    return ui_ScreenWeather;
}

void screen_weather_destroy(lv_obj_t *scr)
{
    (void)scr;                        // экран - синглтон, его указатель лежит в ui_ScreenWeather
    logic_deinit();
    ui_ScreenWeather_screen_destroy();     // lv_obj_del + обнуление глобальных ui_*
}
