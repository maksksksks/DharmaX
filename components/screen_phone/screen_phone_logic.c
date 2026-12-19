#include "screen_phone_logic.h"
#include "ui.h"
#include "app_events.h"
#include "app_ui_lock.h"
#include "svc_store.h"
#include "svc_ble_sync.h"
#include "esp_event.h"
#include "esp_log.h"
#include <stdio.h>

static const char *TAG = "SCREEN_PHONE";

LV_FONT_DECLARE(lv_font_montserrat_26_cyrillic);

static lv_obj_t *lbl_title;
static lv_obj_t *lbl_artist;
static lv_obj_t *lbl_play_icon;
static lv_obj_t *bar_progress;
static lv_obj_t *lbl_time_elapsed, *lbl_time_total;

static bool s_is_playing = false;
static app_evt_sub_t s_sub_media;

// Стили общие для всех кнопок (один набор на экран, а не по 7 локальных копий)
static lv_style_t st_btn, st_btn_pressed, st_play, st_play_pressed;
static bool s_styles_ready = false;

static void format_mmss(uint32_t seconds, char *buf, size_t buf_sz)
{
    snprintf(buf, buf_sz, "%lu:%02lu", (unsigned long)(seconds / 60), (unsigned long)(seconds % 60));
}

static void init_styles(void)
{
    if (s_styles_ready) return;
    lv_style_init(&st_btn);
    lv_style_set_radius(&st_btn, LV_RADIUS_CIRCLE);
    lv_style_set_bg_opa(&st_btn, LV_OPA_COVER);
    lv_style_set_bg_color(&st_btn, lv_color_hex(UI_COLOR_SURFACE));
    lv_style_set_text_color(&st_btn, lv_color_hex(UI_COLOR_ACCENT));
    lv_style_set_shadow_width(&st_btn, 0);

    lv_style_init(&st_btn_pressed);
    lv_style_set_bg_color(&st_btn_pressed, lv_color_hex(UI_COLOR_SURFACE_ALT));

    lv_style_init(&st_play);
    lv_style_set_radius(&st_play, LV_RADIUS_CIRCLE);
    lv_style_set_bg_opa(&st_play, LV_OPA_COVER);
    lv_style_set_bg_color(&st_play, lv_color_hex(UI_COLOR_ACCENT));
    lv_style_set_text_color(&st_play, lv_color_hex(0x000000));
    lv_style_set_shadow_width(&st_play, 0);

    lv_style_init(&st_play_pressed);
    lv_style_set_bg_color(&st_play_pressed, lv_color_hex(UI_COLOR_ACCENT_DIM));
    s_styles_ready = true;
}

// Одна функция на все кнопки: код действия для телефона едет в user_data
static void action_btn_cb(lv_event_t *e)
{
    send_action_to_phone((uint8_t)(uintptr_t)lv_event_get_user_data(e));
}

static void play_btn_cb(lv_event_t *e)
{
    (void)e;
    send_action_to_phone(ACTION_MEDIA_PLAY_PAUSE);
    s_is_playing = !s_is_playing;                    // оптимистично; точное состояние придёт из хранилища
    lv_label_set_text(lbl_play_icon, s_is_playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
}

// Круглая кнопка: диаметр, подпись/символ, шрифт, центр относительно центра экрана
static lv_obj_t *make_btn(const char *text, const lv_font_t *font, int32_t d, int32_t cx, int32_t cy,
                          bool primary, lv_event_cb_t cb, uint8_t action)
{
    lv_obj_t *btn = lv_button_create(ui_ScreenPhone);
    lv_obj_remove_style_all(btn);
    lv_obj_add_style(btn, primary ? &st_play : &st_btn, LV_PART_MAIN);
    lv_obj_add_style(btn, primary ? &st_play_pressed : &st_btn_pressed, LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_size(btn, d, d);
    lv_obj_align(btn, LV_ALIGN_TOP_LEFT, cx - d / 2, cy - d / 2);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, (void *)(uintptr_t)action);

    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN);
    lv_obj_center(lbl);
    return btn;
}

/*
 * Раскладка (экран 280 x 456), сверху вниз:
 *   название, исполнитель (шрифт 26)
 *   громкость -  / +
 *   квадрат: в вершинах -15 c, +15 c (сверху) и предыдущий, следующий (снизу),
 *            в центре квадрата - большая Play
 *   время, прогресс-бар (самый низ)
 */
#define CX        140            // центр экрана по X
#define SQ_CY     258            // центр квадрата по Y
#define SQ_OFF    78             // от центра до вершин квадрата
#define D_PLAY    108
#define D_CORNER  72

static void build_player_ui(void)
{
    UI_APPLY_SCREEN_BG(ui_ScreenPhone);
    init_styles();

    lbl_title = lv_label_create(ui_ScreenPhone);
    lv_label_set_text(lbl_title, "No media");
    lv_obj_set_size(lbl_title, lv_pct(92), lv_font_get_line_height(&lv_font_montserrat_26_cyrillic));   // фикс. высота: иначе DOT-режим переносит строку
    lv_label_set_long_mode(lbl_title, LV_LABEL_LONG_DOT);     // многоточие дешевле бегущей строки: без анимации
    lv_obj_set_style_text_align(lbl_title, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_align(lbl_title, LV_ALIGN_TOP_MID, 0, 10);
    lv_obj_set_style_text_color(lbl_title, lv_color_hex(UI_COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl_title, &lv_font_montserrat_26_cyrillic, LV_PART_MAIN);

    lbl_artist = lv_label_create(ui_ScreenPhone);
    lv_label_set_text(lbl_artist, "-");
    lv_obj_set_size(lbl_artist, lv_pct(92), lv_font_get_line_height(&lv_font_montserrat_26_cyrillic));   // фикс. высота: иначе DOT-режим переносит строку
    lv_label_set_long_mode(lbl_artist, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_align(lbl_artist, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_align(lbl_artist, LV_ALIGN_TOP_MID, 0, 46);
    lv_obj_set_style_text_color(lbl_artist, lv_color_hex(UI_COLOR_TEXT_SECONDARY), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl_artist, &lv_font_montserrat_26_cyrillic, LV_PART_MAIN);

    // Громкость: две кнопки над квадратом
    make_btn(LV_SYMBOL_VOLUME_MID, &lv_font_montserrat_30, 56, CX - 62, 112, false, action_btn_cb, ACTION_MEDIA_VOL_DOWN);
    make_btn(LV_SYMBOL_VOLUME_MAX, &lv_font_montserrat_30, 56, CX + 62, 112, false, action_btn_cb, ACTION_MEDIA_VOL_UP);

    // Вершины квадрата: сверху перемотка, снизу переключение треков
    make_btn("-15", &lv_font_montserrat_26_cyrillic, D_CORNER, CX - SQ_OFF, SQ_CY - SQ_OFF, false, action_btn_cb, ACTION_MEDIA_SEEK_BACK);
    make_btn("+15", &lv_font_montserrat_26_cyrillic, D_CORNER, CX + SQ_OFF, SQ_CY - SQ_OFF, false, action_btn_cb, ACTION_MEDIA_SEEK_FWD);
    make_btn(LV_SYMBOL_PREV, &lv_font_montserrat_30, D_CORNER, CX - SQ_OFF, SQ_CY + SQ_OFF, false, action_btn_cb, ACTION_MEDIA_PREV);
    make_btn(LV_SYMBOL_NEXT, &lv_font_montserrat_30, D_CORNER, CX + SQ_OFF, SQ_CY + SQ_OFF, false, action_btn_cb, ACTION_MEDIA_NEXT);

    // Центр квадрата: Play / Pause
    lv_obj_t *btn_play = make_btn(LV_SYMBOL_PLAY, &lv_font_montserrat_44, D_PLAY, CX, SQ_CY, true, play_btn_cb, 0);
    lbl_play_icon = lv_obj_get_child(btn_play, 0);

    // Самый низ: время и прогресс
    bar_progress = lv_bar_create(ui_ScreenPhone);
    lv_obj_set_size(bar_progress, 224, 10);
    lv_obj_align(bar_progress, LV_ALIGN_BOTTOM_MID, 0, -18);
    lv_bar_set_range(bar_progress, 0, 1000);
    lv_bar_set_value(bar_progress, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(bar_progress, lv_color_hex(UI_COLOR_SURFACE_ALT), LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar_progress, lv_color_hex(UI_COLOR_ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_radius(bar_progress, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_radius(bar_progress, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);

    lbl_time_elapsed = lv_label_create(ui_ScreenPhone);
    lv_label_set_text(lbl_time_elapsed, "0:00");
    lv_obj_align_to(lbl_time_elapsed, bar_progress, LV_ALIGN_OUT_TOP_LEFT, 0, -6);
    lv_obj_set_style_text_color(lbl_time_elapsed, lv_color_hex(UI_COLOR_TEXT_SECONDARY), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl_time_elapsed, &lv_font_montserrat_14, LV_PART_MAIN);

    lbl_time_total = lv_label_create(ui_ScreenPhone);
    lv_label_set_text(lbl_time_total, "0:00");
    lv_obj_align_to(lbl_time_total, bar_progress, LV_ALIGN_OUT_TOP_RIGHT, 0, -6);
    lv_obj_set_style_text_color(lbl_time_total, lv_color_hex(UI_COLOR_TEXT_SECONDARY), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl_time_total, &lv_font_montserrat_14, LV_PART_MAIN);
}

static void show_media(const media_data_t *m)
{
    lv_label_set_text(lbl_title, m->title[0] ? m->title : "No media");
    lv_label_set_text(lbl_artist, m->artist[0] ? m->artist : "-");

    s_is_playing = m->is_playing;
    lv_label_set_text(lbl_play_icon, s_is_playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);

    char buf[8];
    format_mmss(m->position_sec, buf, sizeof(buf));
    lv_label_set_text(lbl_time_elapsed, buf);
    format_mmss(m->duration_sec, buf, sizeof(buf));
    lv_label_set_text(lbl_time_total, buf);

    int32_t progress = 0;
    if (m->duration_sec > 0) {
        progress = (int32_t)((uint64_t)m->position_sec * 1000 / m->duration_sec);
    }
    lv_bar_set_value(bar_progress, progress, LV_ANIM_OFF);   // анимация бара дороже, чем пользы от неё
}

static void media_event_handler(void *arg, esp_event_base_t base, int32_t id, void *event_data)
{
    (void)arg; (void)base; (void)id;
    if (!app_ui_lock(100)) return;           // esp_event-задача: LVGL только под мьютексом с таймаутом
    if (lbl_title != NULL) show_media((const media_data_t *)event_data);
    app_ui_unlock();
}

static void logic_init(void)
{
    build_player_ui();
    app_evt_subscribe(&s_sub_media, EVT_STORE_MEDIA_UPDATED, media_event_handler, NULL);
    media_data_t m;
    if (store_get_media(&m)) show_media(&m);      // последнее состояние плеера из хранилища
    ESP_LOGI(TAG, "Phone (player) screen logic initialized");
}

static void logic_deinit(void)
{
    app_evt_unsubscribe(&s_sub_media);
    s_is_playing = false;
    lbl_title = lbl_artist = NULL;
    lbl_play_icon = NULL;
    bar_progress = NULL;
    lbl_time_elapsed = lbl_time_total = NULL;
}

lv_obj_t *screen_phone_create(void)
{
    ui_ScreenPhone_screen_init();
    logic_init();
    if (store_get_link()) send_action_to_phone(ACTION_SCREEN_PLAYER_OPENED);   // приложение начнёт слать позицию
    return ui_ScreenPhone;
}

void screen_phone_destroy(lv_obj_t *scr)
{
    (void)scr;                        // экран - синглтон, его указатель лежит в ui_ScreenPhone
    if (store_get_link()) send_action_to_phone(ACTION_SCREEN_PLAYER_CLOSED);   // в начале destroy (ТЗ п. 1.1)
    logic_deinit();                   // 1) подписки  2) таймеры  3) указатели на виджеты
    ui_ScreenPhone_screen_destroy();     // lv_obj_del + обнуление глобальных ui_*
}
