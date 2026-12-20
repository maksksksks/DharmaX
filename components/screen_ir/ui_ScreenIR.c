// Hand-written screen: экран-пульт для управления ИК-светодиодом.
// TabView с 3 вкладками (Samsung / TCL / Extra), в каждой - сетка квадратных кнопок
// (2 колонки, вертикальная прокрутка без полос).

#include "ui.h"
#include "app_nav.h"
#include "screen_ir_logic.h"

LV_FONT_DECLARE(lv_font_montserrat_14_cyrillic);

lv_obj_t * ui_ScreenIR = NULL;
lv_obj_t * ui_IRTabView = NULL;

// event funtions
// event funtions
void ui_event_ScreenIR(lv_event_t * e)
{
lv_event_code_t event_code = lv_event_get_code(e);
if (event_code == LV_EVENT_GESTURE && lv_indev_get_gesture_dir(lv_indev_active()) == LV_DIR_LEFT) {
lv_indev_wait_release(lv_indev_active());
nav_replace_ex("sys", LV_SCR_LOAD_ANIM_MOVE_LEFT, 500);
}
}

// =========================================================
// Сетка квадратных кнопок пульта (ТЗ п. 3.9)
// =========================================================
// Высота ряда прежнего списка H = 54 px (set_height(54); измерено рендером до правки: ряд 233 x 54).
// Сторона квадрата S = 2 * H = 108 px.
#define IR_ROW_H_OLD   54
#define IR_BTN_S       (2 * IR_ROW_H_OLD)
#define IR_PAD         8
#define IR_GAP         8
// Две колонки, если 2*S + 24 <= 280 (24 = два поля + зазор), иначе одна по центру
#define IR_COLS        ((2 * IR_BTN_S + 3 * IR_PAD) <= 280 ? 2 : 1)
#define IR_LIST_W      (IR_COLS * IR_BTN_S + (IR_COLS - 1) * IR_GAP + 2 * IR_PAD)

typedef struct {
    ir_device_t device;
    ir_cmd_id_t cmd;
} ir_btn_user_data_t;

static void remote_row_event_cb(lv_event_t * e)
{
    ir_btn_user_data_t * ud = (ir_btn_user_data_t *)lv_event_get_user_data(e);
    if (lv_event_get_code(e) == LV_EVENT_DELETE) {   // экран пересоздаётся: чистим за собой
        lv_free(ud);
        return;
    }
    if (lv_event_get_code(e) != LV_EVENT_CLICKED) return;
    screen_ir_handle_button(ud->device, ud->cmd);
}

// Общие стили на все кнопки; нажатие - смена цвета фона без анимаций
static lv_style_t st_ir_btn, st_ir_btn_pr;
static bool s_ir_styles_ready = false;

static void init_ir_styles(void)
{
    if (s_ir_styles_ready) return;
    lv_style_init(&st_ir_btn);
    lv_style_set_radius(&st_ir_btn, 18);
    lv_style_set_bg_opa(&st_ir_btn, LV_OPA_COVER);
    lv_style_set_bg_color(&st_ir_btn, lv_color_hex(UI_COLOR_SURFACE));
    lv_style_set_border_width(&st_ir_btn, 1);
    lv_style_set_border_color(&st_ir_btn, lv_color_hex(UI_COLOR_BORDER));
    lv_style_set_shadow_width(&st_ir_btn, 0);
    lv_style_init(&st_ir_btn_pr);
    lv_style_set_bg_color(&st_ir_btn_pr, lv_color_hex(UI_COLOR_SURFACE_ALT));
    s_ir_styles_ready = true;
}

// Квадратная кнопка: символ сверху (30), подпись снизу (14 cyrillic, до 2 строк, по центру)
static void make_remote_row(lv_obj_t * parent, const char * symbol, const char * text,
                            ir_device_t device, ir_cmd_id_t cmd)
{
    lv_obj_t * btn = lv_button_create(parent);
    lv_obj_remove_style_all(btn);
    lv_obj_add_style(btn, &st_ir_btn, LV_PART_MAIN);
    lv_obj_add_style(btn, &st_ir_btn_pr, LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_size(btn, IR_BTN_S, IR_BTN_S);
    lv_obj_remove_flag(btn, LV_OBJ_FLAG_SCROLLABLE);

    ir_btn_user_data_t * ud = lv_malloc(sizeof(ir_btn_user_data_t));
    ud->device = device;
    ud->cmd = cmd;
    lv_obj_add_event_cb(btn, remote_row_event_cb, LV_EVENT_ALL, ud);

    lv_obj_t * lbl_icon = lv_label_create(btn);
    lv_label_set_text_static(lbl_icon, symbol);
    lv_obj_align(lbl_icon, LV_ALIGN_TOP_MID, 0, 18);
    lv_obj_set_style_text_color(lbl_icon, lv_color_hex(UI_COLOR_ACCENT), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl_icon, &lv_font_montserrat_30, LV_PART_MAIN);

    lv_obj_t * lbl_text = lv_label_create(btn);
    lv_label_set_text_static(lbl_text, text);
    lv_obj_set_width(lbl_text, IR_BTN_S - 12);
    lv_label_set_long_mode(lbl_text, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(lbl_text, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_align(lbl_text, LV_ALIGN_BOTTOM_MID, 0, -12);
    lv_obj_set_style_text_color(lbl_text, lv_color_hex(UI_COLOR_TEXT_PRIMARY), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl_text, &lv_font_montserrat_14_cyrillic, LV_PART_MAIN);
}

static lv_obj_t * make_tab_list(lv_obj_t * tab)
{
    init_ir_styles();
    lv_obj_t * list = lv_obj_create(tab);
    lv_obj_remove_style_all(list);
    lv_obj_set_size(list, IR_LIST_W, lv_pct(100));
    lv_obj_align(list, LV_ALIGN_TOP_MID, 0, 0);          // колонки по центру экрана
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_all(list, IR_PAD, LV_PART_MAIN);
    lv_obj_set_style_pad_gap(list, IR_GAP, LV_PART_MAIN);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);          // вертикальная прокрутка
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scroll_snap_y(list, LV_SCROLL_SNAP_NONE);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
    return list;
}

// Стандартный набор кнопок для телевизора: вкл/выкл, громкость, каналы,
// источник, стрелки. 11 строк - на экране видно ~6, остальное - скроллом.
static void build_tv_tab(lv_obj_t * tab, ir_device_t device)
{
    lv_obj_t * list = make_tab_list(tab);
    make_remote_row(list, LV_SYMBOL_POWER, "Power",       device, IR_CMD_POWER);
    make_remote_row(list, LV_SYMBOL_VOLUME_MAX, "Vol +",  device, IR_CMD_VOL_UP);
    make_remote_row(list, LV_SYMBOL_VOLUME_MID, "Vol -",  device, IR_CMD_VOL_DOWN);
    make_remote_row(list, LV_SYMBOL_PLUS, "Channel +",    device, IR_CMD_CH_UP);
    make_remote_row(list, LV_SYMBOL_MINUS, "Channel -",   device, IR_CMD_CH_DOWN);
    make_remote_row(list, LV_SYMBOL_LIST, "Source",       device, IR_CMD_SOURCE);
    make_remote_row(list, LV_SYMBOL_UP, "Up",             device, IR_CMD_UP);
    make_remote_row(list, LV_SYMBOL_DOWN, "Down",         device, IR_CMD_DOWN);
    make_remote_row(list, LV_SYMBOL_LEFT, "Left",         device, IR_CMD_LEFT);
    make_remote_row(list, LV_SYMBOL_RIGHT, "Right",       device, IR_CMD_RIGHT);
    make_remote_row(list, LV_SYMBOL_OK, "OK",             device, IR_CMD_OK);
}

// Доп. пульт: просто 8 настраиваемых кнопок под любые устройства.
static void build_extra_tab(lv_obj_t * tab)
{
    lv_obj_t * list = make_tab_list(tab);
    make_remote_row(list, LV_SYMBOL_SETTINGS, "Button 1", IR_DEVICE_EXTRA, IR_CMD_EXTRA_1);
    make_remote_row(list, LV_SYMBOL_SETTINGS, "Button 2", IR_DEVICE_EXTRA, IR_CMD_EXTRA_2);
    make_remote_row(list, LV_SYMBOL_SETTINGS, "Button 3", IR_DEVICE_EXTRA, IR_CMD_EXTRA_3);
    make_remote_row(list, LV_SYMBOL_SETTINGS, "Button 4", IR_DEVICE_EXTRA, IR_CMD_EXTRA_4);
    make_remote_row(list, LV_SYMBOL_SETTINGS, "Button 5", IR_DEVICE_EXTRA, IR_CMD_EXTRA_5);
    make_remote_row(list, LV_SYMBOL_SETTINGS, "Button 6", IR_DEVICE_EXTRA, IR_CMD_EXTRA_6);
    make_remote_row(list, LV_SYMBOL_SETTINGS, "Button 7", IR_DEVICE_EXTRA, IR_CMD_EXTRA_7);
    make_remote_row(list, LV_SYMBOL_SETTINGS, "Button 8", IR_DEVICE_EXTRA, IR_CMD_EXTRA_8);
}

void ui_ScreenIR_screen_init(void)
{
    ui_ScreenIR = lv_obj_create(NULL);
    lv_obj_remove_flag(ui_ScreenIR, LV_OBJ_FLAG_SCROLLABLE);
    UI_APPLY_SCREEN_BG(ui_ScreenIR);

    ui_IRTabView = lv_tabview_create(ui_ScreenIR);
    lv_tabview_set_tab_bar_size(ui_IRTabView, 44);
    lv_obj_set_size(ui_IRTabView, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(ui_IRTabView, lv_color_hex(UI_COLOR_BG), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ui_IRTabView, 255, LV_PART_MAIN);

    lv_obj_t * tab_bar = lv_tabview_get_tab_bar(ui_IRTabView);
    lv_obj_set_style_bg_color(tab_bar, lv_color_hex(UI_COLOR_SURFACE), LV_PART_MAIN);
    lv_obj_set_style_text_color(tab_bar, lv_color_hex(UI_COLOR_TEXT_SECONDARY), LV_PART_ITEMS);
    lv_obj_set_style_text_color(tab_bar, lv_color_hex(UI_COLOR_ACCENT), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_border_color(tab_bar, lv_color_hex(UI_COLOR_ACCENT), LV_PART_ITEMS | LV_STATE_CHECKED);

    lv_obj_t * tab_samsung = lv_tabview_add_tab(ui_IRTabView, "Samsung");
    lv_obj_t * tab_tcl     = lv_tabview_add_tab(ui_IRTabView, "TCL");
    lv_obj_t * tab_extra   = lv_tabview_add_tab(ui_IRTabView, "Extra");
    UI_APPLY_SCREEN_BG(tab_samsung);
    UI_APPLY_SCREEN_BG(tab_tcl);
    UI_APPLY_SCREEN_BG(tab_extra);

    build_tv_tab(tab_samsung, IR_DEVICE_SAMSUNG);
    build_tv_tab(tab_tcl, IR_DEVICE_TCL);
    build_extra_tab(tab_extra);

    lv_obj_add_event_cb(ui_ScreenIR, ui_event_ScreenIR, LV_EVENT_ALL, NULL);
}

void ui_ScreenIR_screen_destroy(void)
{
    if (ui_ScreenIR) lv_obj_del(ui_ScreenIR);

    ui_ScreenIR = NULL;
    ui_IRTabView = NULL;
}
