#include "screen_phone_logic.h"
#include "player_clock.h"
#include "ui.h"
#include "app_events.h"
#include "app_ui_lock.h"
#include "svc_store.h"
#include "svc_ble_sync.h"
#include "esp_event.h"
#include "esp_log.h"
#include <stdio.h>
#include <string.h>

static const char *TAG = "SCREEN_PHONE";

LV_FONT_DECLARE(lv_font_montserrat_26_cyrillic);

static lv_obj_t *lbl_title;
static lv_obj_t *lbl_artist;
static lv_obj_t *lbl_play_icon;
static lv_obj_t *bar_progress;
static lv_obj_t *lbl_time_elapsed, *lbl_time_total;

static bool s_is_playing = false;
static uint32_t s_toggle_tick = 0;          // когда пользователь нажал Play/Pause на часах
static bool s_toggle_pending = false;
#define TOGGLE_HOLD_MS   2000               // столько мы не даём "старому" пакету телефона вернуть иконку назад
#define POS_JUMP_MS      2000               // меньшие расхождения позиции не применяем: часы ведут её сами
static app_evt_sub_t s_sub_media;

// Ход позиции между пакетами (ТЗ п. 3.6): опорная точка + lv_timer 1 с, живёт только пока жив экран.
// Тик перерисовывает только время и бар и работает только при воспроизведении (иначе таймер на паузе).
static player_clock_t s_clock;
static lv_timer_t *s_pos_timer = NULL;
static uint32_t s_last_shown_sec = UINT32_MAX;        // что сейчас показано; чтобы не трогать виджеты зря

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

static void apply_timer_state(void);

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
    s_toggle_tick = lv_tick_get();
    s_toggle_pending = true;
    lv_label_set_text(lbl_play_icon, s_is_playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
    // Опорная точка = позиция в момент нажатия: иначе после паузы позиция "убежит" на время паузы
    const uint32_t now = lv_tick_get();
    player_clock_set(&s_clock, player_clock_pos_ms(&s_clock, now), s_clock.dur_ms, s_is_playing, now);
    apply_timer_state();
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
 * Раскладка (экран 280 x 456), сверху вниз; координаты - центры кнопок (ТЗ п. 3.6):
 *   название (y=10), исполнитель (y=46)
 *   перемотка -15 c / +15 c            d=60  (74,106) / (206,106)
 *   вершины виртуального квадрата со стороной 160 px вокруг Play:
 *     громкость - / +                  d=88  (60,184) / (220,184)
 *     Play / Pause в центре            d=104 (140,264)
 *     предыдущий / следующий           d=88  (60,344) / (220,344)
 *   время и прогресс-бар (самый низ)
 *
 * Отличие от ТЗ на 2 px: ТЗ даёт верхний ряд y=108 и вершины y=182, расстояние между центрами
 * кнопок 75.3 px при сумме радиусов 30+44=74 (зазор 1.3 px, а требуется >= 4). Верхний ряд поднят
 * на 2 px, а весь квадрат опущен на 2 px (184/264/344): зазор 5.2 px, квадрат по-прежнему 160 px,
 * Play точно в его центре. Проверяется в host/render (scene_phone).
 */
#define CX            140            // центр экрана по X
#define D_SEEK        60
#define SEEK_DX       66             // от центра экрана до кнопок перемотки по X
#define SEEK_CY       106
#define SQ_CY         264            // центр квадрата = центр Play
#define SQ_OFF        80             // от центра до вершин квадрата (по X и по Y)
#define D_PLAY        104
#define D_CORNER      88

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

    // Верхний ряд: перемотка
    make_btn("-15", &lv_font_montserrat_26_cyrillic, D_SEEK, CX - SEEK_DX, SEEK_CY, false, action_btn_cb, ACTION_MEDIA_SEEK_BACK);
    make_btn("+15", &lv_font_montserrat_26_cyrillic, D_SEEK, CX + SEEK_DX, SEEK_CY, false, action_btn_cb, ACTION_MEDIA_SEEK_FWD);

    // Вершины квадрата: сверху громкость, снизу переключение треков
    make_btn(LV_SYMBOL_VOLUME_MID, &lv_font_montserrat_30, D_CORNER, CX - SQ_OFF, SQ_CY - SQ_OFF, false, action_btn_cb, ACTION_MEDIA_VOL_DOWN);
    make_btn(LV_SYMBOL_VOLUME_MAX, &lv_font_montserrat_30, D_CORNER, CX + SQ_OFF, SQ_CY - SQ_OFF, false, action_btn_cb, ACTION_MEDIA_VOL_UP);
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

// Позиция + бар из s_clock. Меняет виджеты только когда сменилась показываемая секунда.
static void show_position(void)
{
    const uint32_t pos_ms = player_clock_pos_ms(&s_clock, lv_tick_get());
    const uint32_t sec = pos_ms / 1000;
    if (sec == s_last_shown_sec) return;
    s_last_shown_sec = sec;

    char buf[8];
    format_mmss(sec, buf, sizeof(buf));
    lv_label_set_text(lbl_time_elapsed, buf);

    int32_t progress = 0;
    if (s_clock.dur_ms > 0) progress = (int32_t)((uint64_t)pos_ms * 1000 / s_clock.dur_ms);
    lv_bar_set_value(bar_progress, progress, LV_ANIM_OFF);   // анимация бара дороже, чем пользы от неё
}

static void apply_timer_state(void)
{
    if (s_pos_timer == NULL) return;
    if (s_clock.playing) lv_timer_resume(s_pos_timer);
    else lv_timer_pause(s_pos_timer);
}

static void pos_timer_cb(lv_timer_t *t)
{
    (void)t;
    if (!s_clock.playing) return;      // страховка: на паузе таймер и так остановлен
    show_position();
}

static void show_media(const media_data_t *m)
{
    lv_label_set_text(lbl_title, m->title[0] ? m->title : "No media");
    lv_label_set_text(lbl_artist, m->artist[0] ? m->artist : "-");

    char buf[8];
    format_mmss(m->duration_sec, buf, sizeof(buf));
    lv_label_set_text(lbl_time_total, buf);

    const uint32_t now = lv_tick_get();
    bool playing = m->is_playing;

    // Пакет, отправленный телефоном ДО нашего нажатия, приходит позже и показывает старое состояние:
    // иконка Play/Pause мигала туда-обратно. В течение TOGGLE_HOLD_MS после нажатия верим себе.
    if (s_toggle_pending) {
        if (lv_tick_elaps(s_toggle_tick) < TOGGLE_HOLD_MS && playing != s_is_playing) playing = s_is_playing;
        else s_toggle_pending = false;
    }
    s_is_playing = playing;
    lv_label_set_text(lbl_play_icon, playing ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);

    // Позицию из пакета применяем, только если она заметно (> POS_JUMP_MS) расходится с нашей, либо сменился
    // трек/состояние: иначе каждая поправка раз в 15 с дёргала бы время на секунду туда-сюда.
    const uint32_t new_pos = m->position_sec * 1000u;
    const uint32_t new_dur = m->duration_sec * 1000u;
    const uint32_t cur_pos = player_clock_pos_ms(&s_clock, now);
    const uint32_t diff = cur_pos > new_pos ? cur_pos - new_pos : new_pos - cur_pos;
    const bool same_stream = (s_clock.dur_ms == new_dur) && (s_clock.playing == playing);
    if (!same_stream || diff >= POS_JUMP_MS) {
        player_clock_set(&s_clock, new_pos, new_dur, playing, now);
    }
    s_last_shown_sec = UINT32_MAX;
    show_position();
    apply_timer_state();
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
    memset(&s_clock, 0, sizeof(s_clock));
    s_last_shown_sec = UINT32_MAX;
    s_pos_timer = lv_timer_create(pos_timer_cb, 1000, NULL);    // удаляется в logic_deinit()
    lv_timer_pause(s_pos_timer);                                // включится, когда начнётся воспроизведение
    app_evt_subscribe(&s_sub_media, EVT_STORE_MEDIA_UPDATED, media_event_handler, NULL);
    media_data_t m;
    if (store_get_media(&m)) show_media(&m);      // последнее состояние плеера из хранилища
    ESP_LOGI(TAG, "Phone (player) screen logic initialized");
}

static void logic_deinit(void)
{
    app_evt_unsubscribe(&s_sub_media);
    if (s_pos_timer) { lv_timer_delete(s_pos_timer); s_pos_timer = NULL; }
    s_is_playing = false;
    s_toggle_pending = false;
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
