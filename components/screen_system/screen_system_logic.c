#include "screen_system_logic.h"
#include "system_format.h"
#include "system_info.h"
#include "ui.h"
#include "app_nav.h"
#include "esp_log.h"
#include <string.h>

LV_FONT_DECLARE(lv_font_montserrat_14_cyrillic);
LV_FONT_DECLARE(lv_font_montserrat_20_cyrillic);

static const char *TAG = "SCREEN_SYSTEM";

// ---------------------------------------------------------------------------
// Экран - вертикально прокручиваемый список «заголовок раздела + строки название / значение» (ТЗ п. 3.4).
// Количество меток фиксировано (6 заголовков + 20 пар), при обновлении меняются только изменившиеся тексты.
// Значение лежит под названием на всю ширину с переносом: так длинные строки (причина сброса, SD, BLE)
// не обрезаются и не наезжают на соседние.
// ---------------------------------------------------------------------------
#define LIST_Y        64
#define LIST_PAD_X    12
#define LIST_PAD_BOTTOM 16
#define REFRESH_MS    2000

typedef struct { const char *title; sys_row_t first, last; } section_t;
typedef struct { const char *key; } row_def_t;

static const char *const KEYS[SYS_ROW_COUNT] = {
    [SYS_ROW_CHIP] = "Чип",
    [SYS_ROW_CPU] = "Частота CPU",
    [SYS_ROW_TEMP] = "Температура чипа",
    [SYS_ROW_FW] = "Версия прошивки",
    [SYS_ROW_BUILD] = "Дата сборки",
    [SYS_ROW_IDF] = "ESP-IDF",
    [SYS_ROW_RESET] = "Причина последнего сброса",
    [SYS_ROW_UPTIME] = "Время работы",
    [SYS_ROW_FLASH] = "Flash (размер, скорость)",
    [SYS_ROW_HEAP] = "Куча: свободно / минимум / блок",
    [SYS_ROW_PSRAM] = "PSRAM: размер / свободно",
    [SYS_ROW_STORE] = "Хранилище: увед. / события / новости",
    [SYS_ROW_BATT] = "Заряд, напряжение",
    [SYS_ROW_BRIGHT] = "Яркость",
    [SYS_ROW_BLE] = "BLE",
    [SYS_ROW_MAC] = "MAC (Bluetooth)",
    [SYS_ROW_SD] = "Карта",
    [SYS_ROW_DATE] = "Дата",
    [SYS_ROW_TIME] = "Время",
    [SYS_ROW_TZ] = "Часовой пояс",
    [SYS_ROW_SYNC] = "Время синхронизировано",
};

static const section_t SECTIONS[] = {
    { "Устройство", SYS_ROW_CHIP,  SYS_ROW_UPTIME },
    { "Память",     SYS_ROW_FLASH, SYS_ROW_STORE },
    { "Питание",    SYS_ROW_BATT,  SYS_ROW_BRIGHT },
    { "Связь",      SYS_ROW_BLE,   SYS_ROW_MAC },
    { "Карта SD",   SYS_ROW_SD,    SYS_ROW_SD },
    { "Время",      SYS_ROW_DATE,  SYS_ROW_SYNC },
};

static lv_obj_t *ui_list = NULL;
static lv_obj_t *lbl_val[SYS_ROW_COUNT];
static char s_prev[SYS_ROW_COUNT][SYS_VAL_LEN];       // что сейчас на экране: сравниваем, прежде чем трогать метку
static lv_timer_t *refresh_timer = NULL;

// Насколько надо вытянуть список за край, чтобы это считалось переходом (px)
#define PULL_NAV_PX 36

static void list_released_cb(lv_event_t *e)
{
    lv_obj_t *list = lv_event_get_target_obj(e);
    const int32_t top = lv_obj_get_scroll_top(list);          // < 0: список оттянут вниз от верхнего края
    const int32_t bottom = lv_obj_get_scroll_bottom(list);    // < 0: список оттянут вверх от нижнего края
    if (top <= -PULL_NAV_PX) {
        lv_indev_wait_release(lv_indev_active());
        nav_replace_ex("weather", LV_SCR_LOAD_ANIM_MOVE_BOTTOM, 500);
    } else if (bottom <= -PULL_NAV_PX) {
        lv_indev_wait_release(lv_indev_active());
        nav_replace_ex("notify", LV_SCR_LOAD_ANIM_MOVE_TOP, 500);
    }
}

static lv_obj_t *make_label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color, int32_t margin_top)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_width(l, lv_pct(100));
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    lv_label_set_text_static(l, text);
    lv_obj_set_style_text_font(l, font, LV_PART_MAIN);
    lv_obj_set_style_text_color(l, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_margin_top(l, margin_top, LV_PART_MAIN);
    return l;
}

static void build_ui(void)
{
    UI_APPLY_SCREEN_BG(ui_ScreenSystem);
    lv_obj_set_style_text_color(ui_Label15, lv_color_hex(UI_COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_y(ui_Label15, -190);

    ui_list = lv_obj_create(ui_ScreenSystem);
    lv_obj_remove_style_all(ui_list);
    lv_obj_set_size(ui_list, 280, 456 - LIST_Y);
    lv_obj_set_pos(ui_list, 0, LIST_Y);
    lv_obj_set_flex_flow(ui_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(ui_list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_left(ui_list, LIST_PAD_X, LV_PART_MAIN);
    lv_obj_set_style_pad_right(ui_list, LIST_PAD_X, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(ui_list, LIST_PAD_BOTTOM, LV_PART_MAIN);
    lv_obj_set_style_pad_row(ui_list, 0, LV_PART_MAIN);
    lv_obj_add_flag(ui_list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_scroll_dir(ui_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(ui_list, LV_SCROLLBAR_MODE_OFF);
    // Вертикальные жесты навигации (вверх - уведомления, вниз - погода) на прокручиваемом списке работать не могут:
    // LVGL отдаёт любой вертикальный свайп первому же вертикально прокручиваемому объекту (даже у края, даже без
    // «резинки»), и GESTURE до экрана не доходит. Поэтому уход вверх/вниз сделан «вытягиванием»: если в конце
    // списка потянуть дальше края (резинка) и отпустить - переход. Горизонтальные свайпы идут как жесты экрана.
    lv_obj_add_event_cb(ui_list, list_released_cb, LV_EVENT_RELEASED, NULL);

    memset(lbl_val, 0, sizeof(lbl_val));
    for (unsigned s = 0; s < sizeof(SECTIONS) / sizeof(SECTIONS[0]); s++) {
        make_label(ui_list, SECTIONS[s].title, &lv_font_montserrat_20_cyrillic, UI_COLOR_ACCENT, s == 0 ? 0 : 14);
        for (int r = SECTIONS[s].first; r <= SECTIONS[s].last; r++) {
            make_label(ui_list, KEYS[r], &lv_font_montserrat_14_cyrillic, UI_COLOR_TEXT_SECONDARY, 8);
            lbl_val[r] = make_label(ui_list, "", &lv_font_montserrat_20_cyrillic, UI_COLOR_TEXT_PRIMARY, 0);
        }
    }
    memset(s_prev, 0, sizeof(s_prev));
}

// Собрать, отформатировать и поменять только то, что изменилось
static void refresh(void)
{
    static sys_info_t info;          // статические: ~600 байт не кладём в стек таймера LVGL
    static sys_view_t view;
    system_info_collect(&info);
    system_format(&info, &view);
    for (int r = 0; r < SYS_ROW_COUNT; r++) {
        if (lbl_val[r] == NULL) continue;
        if (strcmp(s_prev[r], view.val[r]) == 0) continue;
        strlcpy(s_prev[r], view.val[r], sizeof(s_prev[r]));
        lv_label_set_text(lbl_val[r], s_prev[r]);
    }
}

static void refresh_timer_cb(lv_timer_t *t)
{
    (void)t;
    refresh();
}

static void logic_init(void)
{
    build_ui();
    system_info_sensor_start();                                   // датчик температуры только пока экран открыт
    refresh();
    refresh_timer = lv_timer_create(refresh_timer_cb, REFRESH_MS, NULL);
    ESP_LOGI(TAG, "System screen logic initialized");
}

static void logic_deinit(void)
{
    if (refresh_timer) { lv_timer_delete(refresh_timer); refresh_timer = NULL; }
    system_info_sensor_stop();
    ui_list = NULL;
    memset(lbl_val, 0, sizeof(lbl_val));
}

lv_obj_t *screen_system_create(void)
{
    ui_ScreenSystem_screen_init();
    logic_init();
    return ui_ScreenSystem;
}

void screen_system_destroy(lv_obj_t *scr)
{
    (void)scr;                        // экран - синглтон, его указатель лежит в ui_ScreenSystem
    logic_deinit();                   // 1) подписки  2) таймеры  3) указатели на виджеты
    ui_ScreenSystem_screen_destroy();     // lv_obj_del + обнуление глобальных ui_*
}
