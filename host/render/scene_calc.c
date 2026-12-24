// Сцена: настоящий калькулятор (ui_ScreenCalc.c + screen_calc_logic.c), ТЗ п. 3.8
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "harness.h"
#include "ui.h"
#include "screen_calc_logic.h"

void nav_replace_ex(const char *id, lv_screen_load_anim_t a, uint32_t t) { (void)id; (void)a; (void)t; }

static int g_bad;
#define EXPECT(c, ...) do { if (!(c)) { g_bad++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static lv_obj_t *key(const char *text)
{
    for (uint32_t i = 0; i < lv_obj_get_child_count(ui_Container2); i++) {
        lv_obj_t *b = lv_obj_get_child(ui_Container2, i);
        if (strcmp(lv_label_get_text(lv_obj_get_child(b, 0)), text) == 0) return b;
    }
    return NULL;
}
static void press(const char *text)
{
    lv_obj_t *b = key(text);
    EXPECT(b != NULL, "нет кнопки '%s'", text);
    if (b) lv_obj_send_event(b, LV_EVENT_CLICKED, NULL);
}
static void press_seq(const char *keys)          // по одному символу; "D" = backspace
{
    for (const char *p = keys; *p; p++) {
        char t[2] = { *p, 0 };
        press(*p == 'D' ? LV_SYMBOL_BACKSPACE : t);
    }
}
static int32_t label_width(lv_obj_t *l)
{
    const lv_font_t *f = lv_obj_get_style_text_font(l, LV_PART_MAIN);
    int32_t w = 0;
    for (const char *s = lv_label_get_text(l); *s; s++) w += lv_font_get_glyph_width(f, (uint8_t)*s, 0);
    return w;
}
static void clear_all(void) { for (int i = 0; i < 60; i++) press(LV_SYMBOL_BACKSPACE); }

static void check_geometry(void)
{
    lv_area_t a[20];
    int n = 0;
    for (uint32_t i = 0; i < lv_obj_get_child_count(ui_Container2); i++, n++) lv_obj_get_coords(lv_obj_get_child(ui_Container2, i), &a[n]);
    EXPECT(n == 20, "кнопок %d, нужно 20", n);
    for (int i = 0; i < n; i++) {
        int w = lv_area_get_width(&a[i]), h = lv_area_get_height(&a[i]);
        EXPECT(w == 64 && h == 66, "кнопка %d: %dx%d, нужно 64x66", i, w, h);
        EXPECT(a[i].x1 >= 6 && a[i].x2 <= 280 - 6 - 1, "кнопка %d: боковое поле нарушено (%d..%d)", i, a[i].x1, a[i].x2);
        EXPECT(a[i].y2 < 456, "кнопка %d ниже экрана", i);
        for (int j = i + 1; j < n; j++) {
            bool ox = a[i].x1 <= a[j].x2 && a[j].x1 <= a[i].x2, oy = a[i].y1 <= a[j].y2 && a[j].y1 <= a[i].y2;
            EXPECT(!(ox && oy), "кнопки %d и %d перекрываются", i, j);
        }
    }
    printf("  кнопки: первая (%d,%d), последняя (%d,%d)-(%d,%d)\n", a[0].x1, a[0].y1, a[19].x1, a[19].y1, a[19].x2, a[19].y2);
    // зазоры ровно 4 px по обеим осям
    EXPECT(a[1].x1 - a[0].x2 - 1 == 4, "горизонтальный зазор %d", a[1].x1 - a[0].x2 - 1);
    EXPECT(a[4].y1 - a[0].y2 - 1 == 4, "вертикальный зазор %d", a[4].y1 - a[0].y2 - 1);
    // нажатие по зазору - не кнопка
    for (int i = 0; i < 20; i++) {
        if (i % 4 != 3) {
            lv_point_t p = { a[i].x2 + 2, (a[i].y1 + a[i].y2) / 2 };
            lv_obj_t *o = lv_indev_search_obj(ui_ScreenCalc, &p);
            EXPECT(o == NULL || !lv_obj_check_type(o, &lv_button_class), "в зазоре справа от кнопки %d найдена кнопка", i);
        }
        if (i < 16) {
            lv_point_t p = { (a[i].x1 + a[i].x2) / 2, a[i].y2 + 2 };
            lv_obj_t *o = lv_indev_search_obj(ui_ScreenCalc, &p);
            EXPECT(o == NULL || !lv_obj_check_type(o, &lv_button_class), "в зазоре под кнопкой %d найдена кнопка", i);
        }
    }
}

int main(void)
{
    render_init();
    lv_obj_t *scr = screen_calc_create();
    lv_screen_load(scr);
    render_snapshot("out/calc_empty.ppm");
    check_geometry();

    // Вычисления через настоящие кнопки
    press_seq("7*8");
    EXPECT(strcmp(lv_label_get_text(ui_Label19), "7*8") == 0, "выражение '%s'", lv_label_get_text(ui_Label19));
    EXPECT(strcmp(lv_label_get_text(ui_Label20), "56") == 0, "результат '%s'", lv_label_get_text(ui_Label20));
    press("=");
    EXPECT(strcmp(lv_label_get_text(ui_Label19), "56") == 0, "после = '%s'", lv_label_get_text(ui_Label19));
    clear_all();
    press_seq("1+2");
    render_snapshot("out/calc_short.ppm");
    clear_all();
    press_seq("5/0");
    EXPECT(strcmp(lv_label_get_text(ui_Label20), "") == 0, "деление на 0: результат '%s'", lv_label_get_text(ui_Label20));

    // Ширина выражения: 44 -> 34 -> обрезка слева
    clear_all();
    press_seq("12345");
    EXPECT(lv_obj_get_style_text_font(ui_Label19, LV_PART_MAIN) == &lv_font_montserrat_44, "короткое выражение не 44");
    press_seq("678901");
    EXPECT(lv_obj_get_style_text_font(ui_Label19, LV_PART_MAIN) == &lv_font_montserrat_34, "среднее выражение не 34");
    EXPECT(label_width(ui_Label19) <= 268, "ширина %d > 268", (int)label_width(ui_Label19));
    render_snapshot("out/calc_medium.ppm");
    press_seq("234567890123456789012345");
    EXPECT(label_width(ui_Label19) <= 268, "длинное: ширина %d > 268", (int)label_width(ui_Label19));
    const char *t = lv_label_get_text(ui_Label19);
    EXPECT(strlen(t) < 40 && strcmp(t + strlen(t) - 4, "2345") == 0, "обрезка не слева: '%s'", t);
    printf("  длинное выражение показано как '%s' (%d px)\n", t, (int)label_width(ui_Label19));
    render_snapshot("out/calc_long.ppm");

    // Служебные клавиши помещаются в кнопку 64 px
    lv_obj_t *kk[3] = { key("sqrt"), key("+/-"), key(LV_SYMBOL_BACKSPACE) };
    for (int i = 0; i < 3; i++) {
        lv_obj_t *l = lv_obj_get_child(kk[i], 0);
        int32_t w = label_width(l);
        printf("  служебная кнопка %d: текст %d px\n", i, (int)w);
        EXPECT(w <= 64, "текст служебной кнопки %d шире кнопки: %d px", i, (int)w);   // advance символа с запасом по бокам
    }

    screen_calc_destroy(scr);
    printf("scene_calc: %s\n", g_bad ? "ОШИБКИ" : "OK");
    return g_bad ? 1 : 0;
}
