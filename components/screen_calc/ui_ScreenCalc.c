// SquareLine Studio 1.6.1 (каркас экрана), клавиатура с ТЗ п. 3.8 построена таблицей вручную

#include "ui.h"
#include "app_nav.h"
#include <string.h>

lv_obj_t * ui_ScreenCalc = NULL;
lv_obj_t * ui_Container1 = NULL;   // область выражения и результата (верх, 100 px)
lv_obj_t * ui_Label19 = NULL;      // выражение
lv_obj_t * ui_Label20 = NULL;      // результат
lv_obj_t * ui_Container2 = NULL;   // клавиатура 5 x 4
// event funtions
// event funtions
void ui_event_ScreenCalc(lv_event_t * e)
{
lv_event_code_t event_code = lv_event_get_code(e);
if(event_code == LV_EVENT_GESTURE &&  lv_indev_get_gesture_dir(lv_indev_active()) == LV_DIR_LEFT) {
lv_indev_wait_release(lv_indev_active());
nav_replace_ex("calendar", LV_SCR_LOAD_ANIM_MOVE_LEFT, 500);
}
if(event_code == LV_EVENT_GESTURE &&  lv_indev_get_gesture_dir(lv_indev_active()) == LV_DIR_RIGHT) {
lv_indev_wait_release(lv_indev_active());
nav_replace_ex("timeutils", LV_SCR_LOAD_ANIM_MOVE_RIGHT, 500);
}
}

// build funtions

// ---------------------------------------------------------------------------
// Геометрия (экран 280 x 456, ТЗ п. 3.8)
//   поля 6 px, зазор 4 px, кнопка 64 x 66, радиус 18; верх 100 px под выражение и результат.
//   Ряды: 4 + 5*66 + 4*4 = 350, клавиатура высотой 356 от y=100 -> низ кнопок на 450, запас 6 px.
// ---------------------------------------------------------------------------
#define KEY_MARGIN   6
#define KEY_GAP      4
#define KEY_W        64
#define KEY_H        66
#define KEY_RADIUS   18
#define KEYS_TOP     100
#define KEYS_PAD_Y   4

typedef enum { K_NUM, K_OP, K_FUNC, K_EQ } key_kind_t;
// "sqrt" в montserrat_34 шире кнопки (68 px при 64), поэтому у этой клавиши шрифт 26 (52 px)
#define KEY_FONT_SQRT   &lv_font_montserrat_26

typedef struct {
    const char *text;     // что рисуем на кнопке (только символы, которые есть в шрифте кнопки)
    const char *code;     // что уходит в колбэк (user_data): символ для выражения или имя действия
    key_kind_t  kind;
} key_def_t;

// Шрифты: цифры, точка и операторы - montserrat_44, служебные - montserrat_34.
// В Montserrat нет "×", "÷", "−", "√": операторы остаются ASCII (* / -), а "sqrt" и "+/-" - служебные.
static const key_def_t KEYS[5][4] = {
    { {LV_SYMBOL_BACKSPACE, "del", K_FUNC}, {"/", "/", K_OP},  {"*", "*", K_OP},  {"+", "+", K_OP} },
    { {"7", "7", K_NUM},  {"8", "8", K_NUM},  {"9", "9", K_NUM},  {"-", "-", K_OP} },
    { {"4", "4", K_NUM},  {"5", "5", K_NUM},  {"6", "6", K_NUM},  {"^", "^", K_OP} },
    { {"1", "1", K_NUM},  {"2", "2", K_NUM},  {"3", "3", K_NUM},  {"sqrt", "sqrt", K_FUNC} },
    { {"+/-", "+/-", K_FUNC}, {"0", "0", K_NUM}, {".", ".", K_NUM}, {"=", "=", K_EQ} },
};

// Общие стили на все 20 кнопок (а не по набору локальных стилей на каждую)
static lv_style_t st_key, st_key_op, st_key_eq, st_key_pr, st_key_eq_pr;
static bool s_styles_ready = false;

static void init_styles(void)
{
    if (s_styles_ready) return;
    lv_style_init(&st_key);
    lv_style_set_radius(&st_key, KEY_RADIUS);
    lv_style_set_bg_opa(&st_key, LV_OPA_COVER);
    lv_style_set_bg_color(&st_key, lv_color_hex(UI_COLOR_SURFACE));
    lv_style_set_text_color(&st_key, lv_color_hex(UI_COLOR_TEXT_PRIMARY));
    lv_style_set_shadow_width(&st_key, 0);

    lv_style_init(&st_key_op);
    lv_style_set_bg_color(&st_key_op, lv_color_hex(UI_COLOR_SURFACE_ALT));
    lv_style_set_text_color(&st_key_op, lv_color_hex(UI_COLOR_ACCENT));

    lv_style_init(&st_key_eq);
    lv_style_set_bg_color(&st_key_eq, lv_color_hex(UI_COLOR_ACCENT));
    lv_style_set_text_color(&st_key_eq, lv_color_hex(0x000000));

    // Нажатие: смена цвета фона без анимаций
    lv_style_init(&st_key_pr);
    lv_style_set_bg_color(&st_key_pr, lv_color_hex(UI_COLOR_ACCENT_DIM));
    lv_style_init(&st_key_eq_pr);
    lv_style_set_bg_color(&st_key_eq_pr, lv_color_hex(UI_COLOR_ACCENT_DIM));
    s_styles_ready = true;
}

void ui_ScreenCalc_build_keys(lv_event_cb_t cb)
{
    init_styles();
    for (int r = 0; r < 5; r++) {
        for (int c = 0; c < 4; c++) {
            const key_def_t *k = &KEYS[r][c];
            lv_obj_t *btn = lv_button_create(ui_Container2);
            lv_obj_remove_style_all(btn);
            lv_obj_add_style(btn, &st_key, LV_PART_MAIN);
            if (k->kind == K_OP || k->kind == K_FUNC) lv_obj_add_style(btn, &st_key_op, LV_PART_MAIN);
            if (k->kind == K_EQ) lv_obj_add_style(btn, &st_key_eq, LV_PART_MAIN);
            lv_obj_add_style(btn, k->kind == K_EQ ? &st_key_eq_pr : &st_key_pr, LV_PART_MAIN | LV_STATE_PRESSED);
            lv_obj_set_size(btn, KEY_W, KEY_H);
            lv_obj_set_pos(btn, KEY_MARGIN + c * (KEY_W + KEY_GAP), KEYS_PAD_Y + r * (KEY_H + KEY_GAP));
            lv_obj_remove_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, (void *)k->code);

            lv_obj_t *lbl = lv_label_create(btn);
            lv_label_set_text_static(lbl, k->text);
            const lv_font_t *font = k->kind == K_FUNC ? &lv_font_montserrat_34 : &lv_font_montserrat_44;
            if (strcmp(k->code, "sqrt") == 0) font = KEY_FONT_SQRT;
            lv_obj_set_style_text_font(lbl, font, LV_PART_MAIN);
            lv_obj_center(lbl);
        }
    }
}

void ui_ScreenCalc_screen_init(void)
{
    ui_ScreenCalc = lv_obj_create(NULL);
    lv_obj_remove_flag(ui_ScreenCalc, LV_OBJ_FLAG_SCROLLABLE);      /// Flags
    lv_obj_set_style_bg_color(ui_ScreenCalc, lv_color_hex(0x000000), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(ui_ScreenCalc, 255, LV_PART_MAIN | LV_STATE_DEFAULT);

    // Верх 100 px: выражение (44/34, прижато вправо) и результат (34, справа внизу)
    ui_Container1 = lv_obj_create(ui_ScreenCalc);
    lv_obj_remove_style_all(ui_Container1);
    lv_obj_set_size(ui_Container1, 280, KEYS_TOP);
    lv_obj_set_pos(ui_Container1, 0, 0);
    lv_obj_remove_flag(ui_Container1, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    ui_Label19 = lv_label_create(ui_Container1);
    lv_obj_remove_style_all(ui_Label19);
    lv_obj_set_size(ui_Label19, 280 - 2 * KEY_MARGIN, 52);
    lv_obj_set_pos(ui_Label19, KEY_MARGIN, 2);
    lv_label_set_long_mode(ui_Label19, LV_LABEL_LONG_CLIP);
    lv_label_set_text(ui_Label19, "0");
    lv_obj_set_style_text_align(ui_Label19, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    lv_obj_set_style_text_color(ui_Label19, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui_Label19, &lv_font_montserrat_44, LV_PART_MAIN);

    ui_Label20 = lv_label_create(ui_Container1);
    lv_obj_remove_style_all(ui_Label20);
    lv_obj_set_size(ui_Label20, 280 - 2 * KEY_MARGIN, 38);
    lv_obj_set_pos(ui_Label20, KEY_MARGIN, KEYS_TOP - 38 - 2);
    lv_label_set_long_mode(ui_Label20, LV_LABEL_LONG_CLIP);
    lv_label_set_text(ui_Label20, "");
    lv_obj_set_style_text_align(ui_Label20, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    lv_obj_set_style_text_color(ui_Label20, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui_Label20, &lv_font_montserrat_34, LV_PART_MAIN);

    // Клавиатура: контейнер без flex (кнопки стоят по координатам таблицы), сам не кликабелен -
    // нажатие в зазор между кнопками ничего не делает
    ui_Container2 = lv_obj_create(ui_ScreenCalc);
    lv_obj_remove_style_all(ui_Container2);
    lv_obj_set_size(ui_Container2, 280, 456 - KEYS_TOP);
    lv_obj_set_pos(ui_Container2, 0, KEYS_TOP);
    lv_obj_remove_flag(ui_Container2, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_add_event_cb(ui_ScreenCalc, ui_event_ScreenCalc, LV_EVENT_ALL, NULL);
}

void ui_ScreenCalc_screen_destroy(void)
{
    if(ui_ScreenCalc) lv_obj_del(ui_ScreenCalc);

    // NULL screen variables
    ui_ScreenCalc = NULL;
    ui_Container1 = NULL;
    ui_Label19 = NULL;
    ui_Label20 = NULL;
    ui_Container2 = NULL;
}
