#include "screen_timeutils_logic.h"
#include "ui.h"
#include "esp_log.h"
#include <stdio.h>
#include <string.h>

#include "svc_timeutils.h"

LV_FONT_DECLARE(lv_font_montserrat_26_cyrillic);
LV_FONT_DECLARE(lv_font_montserrat_72_digits);
LV_FONT_DECLARE(lv_font_montserrat_56_digits);

// ---------------------------------------------------------------------------
// Геометрия (ТЗ п. 3.7). Экран 280 x 456; под вкладки tab bar 50 px -> содержимое 280 x 406.
// ---------------------------------------------------------------------------
#define TAB_H            (456 - 50)
#define ACTION_BTN_W     200      // одиночная кнопка
#define ACTION_BTN_PAIR_W 130     // кнопки в паре
#define ACTION_BTN_H     72
#define ACTION_BTN_PAIR_DX 69     // центры пары: +-69 -> зазор между кнопками 8 px (2*130 + 8 = 268 <= 280)
#define ROLLER_W         84
#define SETUP_ROW_H      240
#define SETUP_ROW_Y      20
#define BTN_GAP_MIN      16       // минимум между барабанами и кнопкой

static const char *TAG = "SCREEN_TIMEUTILS";

// =========================================================
// ============  TAB 1: ТАЙМЕР (3 вертикальных барабана)  ==
// =========================================================
static lv_obj_t *roller_h, *roller_m, *roller_s;
static lv_obj_t *timer_setup_row;
static lv_obj_t *timer_countdown_label;
static lv_obj_t *timer_btn_row;
static lv_obj_t *timer_start_btn, *timer_cancel_btn;

static lv_timer_t *timer_tick = NULL;   // существует только пока экран жив И таймер идёт

static void build_roller_options(char *buf, size_t buf_sz, int max_exclusive)
{
    buf[0] = '\0';
    for (int i = 0; i < max_exclusive; i++) {
        char item[4];
        snprintf(item, sizeof(item), "%02d", i);
        strncat(buf, item, buf_sz - strlen(buf) - 1);
        if (i != max_exclusive - 1) strncat(buf, "\n", buf_sz - strlen(buf) - 1);
    }
}

// Стиль барабана: без обводки, контура, тени и отступов во всех частях и состояниях (ТЗ п. 3.7)
static lv_style_t st_roller_clean, st_roller_main, st_roller_sel;
static bool s_roller_styles_ready = false;

static void init_roller_styles(void)
{
    if (s_roller_styles_ready) return;
    lv_style_init(&st_roller_clean);
    lv_style_set_border_width(&st_roller_clean, 0);
    lv_style_set_outline_width(&st_roller_clean, 0);
    lv_style_set_shadow_width(&st_roller_clean, 0);
    lv_style_set_pad_all(&st_roller_clean, 0);
    lv_style_set_bg_opa(&st_roller_clean, LV_OPA_TRANSP);

    // Невыбранные строки: 34, выбранная: 48. Шаг строк = 40 (шрифт 34) + 16 = 56 = высота строки 48,
    // иначе крупная выбранная цифра налезает на соседние.
    lv_style_init(&st_roller_main);
    lv_style_set_text_font(&st_roller_main, &lv_font_montserrat_34);
    lv_style_set_text_color(&st_roller_main, lv_color_hex(UI_COLOR_TEXT_DISABLED));
    lv_style_set_text_line_space(&st_roller_main, 16);

    lv_style_init(&st_roller_sel);
    lv_style_set_text_font(&st_roller_sel, &lv_font_montserrat_48);
    lv_style_set_text_color(&st_roller_sel, lv_color_hex(UI_COLOR_TEXT_PRIMARY));
    s_roller_styles_ready = true;
}

static lv_obj_t *make_roller(lv_obj_t *parent, int max_exclusive)
{
    static char opts[300];
    build_roller_options(opts, sizeof(opts), max_exclusive);
    init_roller_styles();

    lv_obj_t *roller = lv_roller_create(parent);
    lv_roller_set_options(roller, opts, LV_ROLLER_MODE_INFINITE);
    lv_obj_set_width(roller, ROLLER_W);                                         // 3 * 84 = 252 px

    static const lv_style_selector_t PARTS[] = { LV_PART_MAIN, LV_PART_SELECTED };
    static const lv_state_t STATES[] = { LV_STATE_DEFAULT, LV_STATE_FOCUSED, LV_STATE_EDITED, LV_STATE_PRESSED, LV_STATE_FOCUS_KEY };
    for (unsigned p = 0; p < 2; p++)
        for (unsigned st = 0; st < 5; st++)
            lv_obj_add_style(roller, &st_roller_clean, PARTS[p] | STATES[st]);
    lv_obj_add_style(roller, &st_roller_main, LV_PART_MAIN);
    lv_obj_add_style(roller, &st_roller_sel, LV_PART_SELECTED);
    // Высота считается по шрифту и межстрочному шагу ГЛАВНОЙ части, поэтому - только после добавления стилей
    lv_roller_set_visible_row_count(roller, 3);

    return roller;
}

static void timer_show_remaining(int32_t sec)
{
    char buf[12];
    snprintf(buf, sizeof(buf), "%02ld:%02ld:%02ld", (long)(sec / 3600), (long)((sec / 60) % 60), (long)(sec % 60));
    lv_label_set_text(timer_countdown_label, buf);
}

static void timer_show_setup(bool show)
{
    if (show) lv_obj_remove_flag(timer_setup_row, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(timer_setup_row, LV_OBJ_FLAG_HIDDEN);

    if (!show) lv_obj_remove_flag(timer_countdown_label, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(timer_countdown_label, LV_OBJ_FLAG_HIDDEN);
}

// Только отображение: время берётся из сервиса, сигнал по окончании даёт сам сервис
// (он сработает и без экрана).
static void timer_tick_cb(lv_timer_t *t)
{
    (void)t;
    int32_t left = svc_timer_remaining_sec();
    timer_show_remaining(left);
    if (left <= 0) {
        lv_timer_delete(timer_tick);
        timer_tick = NULL;
    }
}

static void timer_show_running(void)
{
    timer_show_setup(false);
    lv_obj_add_flag(timer_start_btn, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(timer_cancel_btn, LV_OBJ_FLAG_HIDDEN);
    timer_show_remaining(svc_timer_remaining_sec());
    if (!timer_tick) timer_tick = lv_timer_create(timer_tick_cb, 1000, NULL);
}

static void timer_start_cb(lv_event_t *e)
{
    (void)e;
    uint32_t sec = (uint32_t)lv_roller_get_selected(roller_h) * 3600 +
                   (uint32_t)lv_roller_get_selected(roller_m) * 60 +
                   (uint32_t)lv_roller_get_selected(roller_s);
    if (!svc_timer_start(sec)) return;
    timer_show_running();
}

static void timer_cancel_cb(lv_event_t *e)
{
    (void)e;
    svc_timer_cancel();
    if (timer_tick) { lv_timer_delete(timer_tick); timer_tick = NULL; }
    timer_show_setup(true);
    lv_obj_remove_flag(timer_start_btn, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(timer_cancel_btn, LV_OBJ_FLAG_HIDDEN);
}

static lv_obj_t *make_action_btn(lv_obj_t *parent, const char *text, uint32_t color, lv_event_cb_t cb)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_set_size(btn, ACTION_BTN_W, ACTION_BTN_H);
    lv_obj_set_style_radius(btn, ACTION_BTN_H / 2, LV_PART_MAIN);              // 36
    lv_obj_set_style_bg_color(btn, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text_static(lbl, text);
    lv_obj_center(lbl);
    // Чёрный текст нечитаем на тёмной кнопке «Круг»/«Сброс» (SURFACE_ALT) - там светлый
    lv_obj_set_style_text_color(lbl, lv_color_hex(color == UI_COLOR_SURFACE_ALT ? UI_COLOR_TEXT_PRIMARY : 0x000000), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_26_cyrillic, LV_PART_MAIN);
    return btn;
}

static void build_timer_tab(void)
{
    UI_APPLY_SCREEN_BG(ui_TabPageTimer);
    lv_obj_set_style_pad_all(ui_TabPageTimer, 0, LV_PART_MAIN);          // координаты ниже - от края вкладки

    timer_setup_row = lv_obj_create(ui_TabPageTimer);
    lv_obj_remove_style_all(timer_setup_row);
    lv_obj_set_size(timer_setup_row, lv_pct(90), SETUP_ROW_H);           // было 200
    lv_obj_align(timer_setup_row, LV_ALIGN_TOP_MID, 0, SETUP_ROW_Y);
    lv_obj_set_flex_flow(timer_setup_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(timer_setup_row, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    roller_h = make_roller(timer_setup_row, 24);
    roller_m = make_roller(timer_setup_row, 60);
    roller_s = make_roller(timer_setup_row, 60);

    timer_countdown_label = lv_label_create(ui_TabPageTimer);
    lv_label_set_text(timer_countdown_label, "00:00:00");
    lv_obj_set_width(timer_countdown_label, 280);                       // на всю ширину и по центру: всегда посередине
    lv_obj_set_pos(timer_countdown_label, 0, SETUP_ROW_Y + (SETUP_ROW_H - lv_font_get_line_height(&lv_font_montserrat_48)) / 2);
    lv_obj_set_style_text_align(timer_countdown_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_style_text_color(timer_countdown_label, lv_color_hex(UI_COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_text_font(timer_countdown_label, &lv_font_montserrat_48, LV_PART_MAIN);
    lv_obj_add_flag(timer_countdown_label, LV_OBJ_FLAG_HIDDEN);

    // Кнопка под рядом барабанов; сам ряд 240 px (барабаны по центру ряда занимают 168), зазор >= 16 с запасом
    const int32_t btn_y = SETUP_ROW_Y + SETUP_ROW_H + BTN_GAP_MIN;
    timer_start_btn = make_action_btn(ui_TabPageTimer, "Старт", UI_COLOR_ACCENT, timer_start_cb);
    lv_obj_align(timer_start_btn, LV_ALIGN_TOP_MID, 0, btn_y);

    timer_cancel_btn = make_action_btn(ui_TabPageTimer, "Отмена", UI_COLOR_DANGER, timer_cancel_cb);
    lv_obj_align(timer_cancel_btn, LV_ALIGN_TOP_MID, 0, btn_y);
    lv_obj_add_flag(timer_cancel_btn, LV_OBJ_FLAG_HIDDEN);
}

// =========================================================
// ============  TAB 2: СЕКУНДОМЕР  =========================
// =========================================================
// Состояние секундомера хранится в svc_store (его меняет svc_timeutils); здесь - только виджеты.

static lv_obj_t *sw_lbl_hhmm, *sw_lbl_ssms;
static lv_obj_t *sw_btn_left, *sw_btn_right; // левая/правая кнопка, меняют роль по состоянию
static lv_obj_t *sw_laps_list;
static lv_timer_t *sw_tick = NULL;

static void sw_format(int64_t us, char *hhmm, size_t hhmm_sz, char *ssms, size_t ssms_sz)
{
    int64_t total_ms = us / 1000;
    int ms = (int)(total_ms % 1000);
    int64_t total_sec = total_ms / 1000;
    int sec = (int)(total_sec % 60);
    int64_t total_min = total_sec / 60;
    int min = (int)(total_min % 60);
    int hour = (int)(total_min / 60);
    snprintf(hhmm, hhmm_sz, "%02d:%02d", hour, min);
    snprintf(ssms, ssms_sz, "%02d.%03d", sec, ms);
}

static void sw_update_labels(void)
{
    char hhmm[8], ssms[8];
    sw_format(svc_sw_elapsed_us(), hhmm, sizeof(hhmm), ssms, sizeof(ssms));
    lv_label_set_text(sw_lbl_hhmm, hhmm);
    lv_label_set_text(sw_lbl_ssms, ssms);
}

static void sw_tick_cb(lv_timer_t *t)
{
    (void)t;
    sw_update_labels();
}

static void sw_set_buttons_idle(void)
{
    lv_obj_add_flag(sw_btn_left, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(sw_btn_right, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_width(sw_btn_right, ACTION_BTN_W);                 // одна кнопка 200 x 72 по центру
    lv_obj_set_x(sw_btn_right, 0);
    lv_label_set_text(lv_obj_get_child(sw_btn_right, 0), "Старт");
    lv_obj_set_style_bg_color(sw_btn_right, lv_color_hex(UI_COLOR_ACCENT), LV_PART_MAIN);
}

static void sw_set_buttons_running(void)
{
    lv_obj_remove_flag(sw_btn_left, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(sw_btn_right, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_width(sw_btn_left, ACTION_BTN_PAIR_W);             // пара 130 x 72
    lv_obj_set_width(sw_btn_right, ACTION_BTN_PAIR_W);
    lv_obj_set_x(sw_btn_left, -ACTION_BTN_PAIR_DX);
    lv_obj_set_x(sw_btn_right, ACTION_BTN_PAIR_DX);
    lv_label_set_text(lv_obj_get_child(sw_btn_left, 0), "Круг");
    lv_label_set_text(lv_obj_get_child(sw_btn_right, 0), "Пауза");
    lv_obj_set_style_bg_color(sw_btn_left, lv_color_hex(UI_COLOR_SURFACE_ALT), LV_PART_MAIN);
    lv_obj_set_style_bg_color(sw_btn_right, lv_color_hex(UI_COLOR_DANGER), LV_PART_MAIN);
}

static void sw_set_buttons_paused(void)
{
    lv_obj_remove_flag(sw_btn_left, LV_OBJ_FLAG_HIDDEN);
    lv_obj_remove_flag(sw_btn_right, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_width(sw_btn_left, ACTION_BTN_PAIR_W);
    lv_obj_set_width(sw_btn_right, ACTION_BTN_PAIR_W);
    lv_obj_set_x(sw_btn_left, -ACTION_BTN_PAIR_DX);
    lv_obj_set_x(sw_btn_right, ACTION_BTN_PAIR_DX);
    lv_label_set_text(lv_obj_get_child(sw_btn_left, 0), "Сброс");
    lv_label_set_text(lv_obj_get_child(sw_btn_right, 0), "Старт");      // продолжить: "Продолжить" не влезает в 130 px
    lv_obj_set_style_bg_color(sw_btn_left, lv_color_hex(UI_COLOR_SURFACE_ALT), LV_PART_MAIN);
    lv_obj_set_style_bg_color(sw_btn_right, lv_color_hex(UI_COLOR_ACCENT), LV_PART_MAIN);
}

static void sw_add_lap_row(int index, int64_t us)
{
    char hhmm[8], ssms[8], buf[40];
    sw_format(us, hhmm, sizeof(hhmm), ssms, sizeof(ssms));
    snprintf(buf, sizeof(buf), "%2d  %s:%s", index, hhmm, ssms);

    lv_obj_t *lbl = lv_label_create(sw_laps_list);
    lv_label_set_text(lbl, buf);
    lv_obj_set_style_text_color(lbl, lv_color_hex(UI_COLOR_TEXT_SECONDARY), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_20, LV_PART_MAIN);
}

static void sw_apply_state(uint8_t state)
{
    switch (state) {
    case STORE_SW_RUNNING:
        if (!sw_tick) sw_tick = lv_timer_create(sw_tick_cb, 50, NULL);
        sw_set_buttons_running();
        break;
    case STORE_SW_PAUSED:
        if (sw_tick) { lv_timer_delete(sw_tick); sw_tick = NULL; }
        sw_set_buttons_paused();
        break;
    default:
        if (sw_tick) { lv_timer_delete(sw_tick); sw_tick = NULL; }
        sw_set_buttons_idle();
        break;
    }
    sw_update_labels();
}

static void sw_right_btn_cb(lv_event_t *e)
{
    (void)e;
    stopwatch_state_t st;
    store_get_stopwatch(&st);
    switch (st.state) {
    case STORE_SW_IDLE:
        lv_obj_clean(sw_laps_list);
        svc_sw_start();
        break;
    case STORE_SW_RUNNING: svc_sw_pause();  break;
    default:               svc_sw_resume(); break;
    }
    store_get_stopwatch(&st);
    sw_apply_state(st.state);
}

static void sw_left_btn_cb(lv_event_t *e)
{
    (void)e;
    stopwatch_state_t st;
    store_get_stopwatch(&st);
    if (st.state == STORE_SW_RUNNING) {
        if (svc_sw_lap()) {
            store_get_stopwatch(&st);
            sw_add_lap_row(st.laps_total, (int64_t)st.lap_ms[st.lap_count - 1] * 1000);
            if (lv_obj_get_child_count(sw_laps_list) > STORE_LAPS_MAX) lv_obj_delete(lv_obj_get_child(sw_laps_list, 0));
        }
    } else if (st.state == STORE_SW_PAUSED) {
        svc_sw_reset();
        lv_obj_clean(sw_laps_list);
        sw_apply_state(STORE_SW_IDLE);
    }
}

static void build_stopwatch_tab(void)
{
    UI_APPLY_SCREEN_BG(ui_TabPageStopwatch);
    lv_obj_set_style_pad_all(ui_TabPageStopwatch, 0, LV_PART_MAIN);

    // Вертикаль считается цепочкой от высот шрифтов: hh:mm (72) -> ss.ms (56) -> кнопки -> список кругов.
    const int32_t h_big = lv_font_get_line_height(&lv_font_montserrat_72_digits);
    const int32_t h_mid = lv_font_get_line_height(&lv_font_montserrat_56_digits);
    int32_t y = 6;

    sw_lbl_hhmm = lv_label_create(ui_TabPageStopwatch);
    lv_label_set_text(sw_lbl_hhmm, "00:00");
    lv_obj_align(sw_lbl_hhmm, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_set_style_text_color(sw_lbl_hhmm, lv_color_hex(UI_COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_text_font(sw_lbl_hhmm, &lv_font_montserrat_72_digits, LV_PART_MAIN);   // 72 px
    y += h_big + 4;

    sw_lbl_ssms = lv_label_create(ui_TabPageStopwatch);
    lv_label_set_text(sw_lbl_ssms, "00.000");
    lv_obj_align(sw_lbl_ssms, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_set_style_text_color(sw_lbl_ssms, lv_color_hex(UI_COLOR_ACCENT), LV_PART_MAIN);
    lv_obj_set_style_text_font(sw_lbl_ssms, &lv_font_montserrat_56_digits, LV_PART_MAIN);   // 56 px
    y += h_mid + 14;

    sw_btn_left = make_action_btn(ui_TabPageStopwatch, "Круг", UI_COLOR_SURFACE_ALT, sw_left_btn_cb);
    lv_obj_align(sw_btn_left, LV_ALIGN_TOP_MID, -ACTION_BTN_PAIR_DX, y);

    sw_btn_right = make_action_btn(ui_TabPageStopwatch, "Старт", UI_COLOR_ACCENT, sw_right_btn_cb);
    lv_obj_align(sw_btn_right, LV_ALIGN_TOP_MID, 0, y);
    y += ACTION_BTN_H + 10;

    // Список кругов: всё оставшееся место до низа вкладки (с полем 6 px)
    sw_laps_list = lv_obj_create(ui_TabPageStopwatch);
    lv_obj_remove_style_all(sw_laps_list);
    lv_obj_set_size(sw_laps_list, lv_pct(90), TAB_H - y - 6);
    lv_obj_align(sw_laps_list, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_set_flex_flow(sw_laps_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(sw_laps_list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_add_flag(sw_laps_list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(sw_laps_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(sw_laps_list, LV_SCROLLBAR_MODE_OFF);

    sw_set_buttons_idle();
}

static void logic_init(void)
{
    build_timer_tab();
    build_stopwatch_tab();

    // Восстановление из хранилища: таймер и секундомер могли идти, пока экрана не было
    if (svc_timer_remaining_sec() > 0) timer_show_running();

    stopwatch_state_t st;
    store_get_stopwatch(&st);
    for (int i = 0; i < st.lap_count; i++) {
        sw_add_lap_row(st.laps_total - st.lap_count + i + 1, (int64_t)st.lap_ms[i] * 1000);
    }
    sw_apply_state(st.state);

    ESP_LOGI(TAG, "TimeUtils screen logic initialized");
}

static void logic_deinit(void)
{
    // Состояние таймера/секундомера остаётся в svc_store и продолжает идти.
    // Экран снимает только свои LVGL-таймеры и указатели на виджеты.
    if (timer_tick) { lv_timer_delete(timer_tick); timer_tick = NULL; }
    if (sw_tick)    { lv_timer_delete(sw_tick);    sw_tick = NULL; }

    roller_h = roller_m = roller_s = NULL;
    timer_setup_row = timer_countdown_label = timer_btn_row = NULL;
    timer_start_btn = timer_cancel_btn = NULL;
    sw_lbl_hhmm = sw_lbl_ssms = NULL;
    sw_btn_left = sw_btn_right = NULL;
    sw_laps_list = NULL;
}

lv_obj_t *screen_timeutils_create(void)
{
    ui_ScreenTimeUtils_screen_init();
    logic_init();
    return ui_ScreenTimeUtils;
}

void screen_timeutils_destroy(lv_obj_t *scr)
{
    (void)scr;                        // экран - синглтон, его указатель лежит в ui_ScreenTimeUtils
    logic_deinit();                   // 1) подписки  2) таймеры  3) указатели на виджеты
    ui_ScreenTimeUtils_screen_destroy();     // lv_obj_del + обнуление глобальных ui_*
}
