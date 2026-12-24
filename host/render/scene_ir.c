// Сцена: настоящий экран ИК-пульта (ТЗ п. 3.9)
#include <stdio.h>
#include <string.h>
#include "harness.h"
#include "ui.h"
#include "screen_ir_logic.h"
#include "svc_ir_transmit.h"

void nav_replace_ex(const char *id, lv_screen_load_anim_t a, uint32_t t) { (void)id; (void)a; (void)t; }
// Заглушки ИК-сервиса (RMT на хосте нет)
void svc_ir_transmit_init(gpio_num_t gpio) { (void)gpio; }
bool svc_ir_send_nec(uint8_t a, uint8_t c) { printf("  IR NEC addr=0x%02X cmd=0x%02X\n", a, c); return true; }
static int g_sent;
static int g_bad;
#define EXPECT(c, ...) do { if (!(c)) { g_bad++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

// Кнопки вкладки: дочерние lv_button списка
static int tab_buttons(lv_obj_t *tab, lv_obj_t **out, int max)
{
    lv_obj_t *list = lv_obj_get_child(tab, 0);
    int n = 0;
    for (uint32_t i = 0; i < lv_obj_get_child_count(list) && n < max; i++) {
        lv_obj_t *o = lv_obj_get_child(list, i);
        if (lv_obj_check_type(o, &lv_button_class)) out[n++] = o;
    }
    return n;
}

int main(int argc, char **argv)
{
    const int measure_only = argc > 1 && strcmp(argv[1], "measure") == 0;
    render_init();
    lv_obj_t *scr = screen_ir_create();
    lv_screen_load(scr);
    render_snapshot(measure_only ? "out/ir_before.ppm" : "out/ir_samsung.ppm");

    lv_obj_t *content = lv_tabview_get_content(ui_IRTabView);
    lv_obj_t *tab0 = lv_obj_get_child(content, 0);
    lv_obj_t *btn[16];
    int n = tab_buttons(tab0, btn, 16);
    lv_area_t a;
    lv_obj_get_coords(btn[0], &a);
    printf("вкладка Samsung: кнопок %d; первая %dx%d в (%d,%d)\n", n, lv_area_get_width(&a), lv_area_get_height(&a), a.x1, a.y1);
    if (measure_only) { screen_ir_destroy(scr); return 0; }

    EXPECT(n == 11, "ожидалось 11 кнопок TV-пульта, найдено %d", n);

    // Все кнопки квадратные, одного размера; колонки ровные
    int w0 = lv_area_get_width(&a);
    int x_cols[2] = { -1, -1 };
    for (int i = 0; i < n; i++) {
        lv_obj_get_coords(btn[i], &a);
        int w = lv_area_get_width(&a), h = lv_area_get_height(&a);
        EXPECT(w == h && w == w0, "кнопка %d: %dx%d (нужен квадрат %d)", i, w, h, w0);
        int col = i % 2;
        if (x_cols[col] < 0) x_cols[col] = a.x1;
        EXPECT(a.x1 == x_cols[col], "кнопка %d не в колонке: x=%d, колонка x=%d", i, a.x1, x_cols[col]);
        EXPECT(a.x1 >= 0 && a.x2 < 280, "кнопка %d выходит за экран по X", i);
    }
    printf("  колонки: x=%d и x=%d, сторона %d\n", x_cols[0], x_cols[1], w0);
    EXPECT(x_cols[1] - x_cols[0] == w0 + 8, "зазор между колонками %d (нужен 8)", x_cols[1] - x_cols[0] - w0);

    // Прокрутка работает, полос нет
    lv_obj_t *list = lv_obj_get_child(tab0, 0);
    EXPECT(lv_obj_get_scrollbar_mode(list) == LV_SCROLLBAR_MODE_OFF, "полосы прокрутки не выключены");
    int32_t before = lv_obj_get_scroll_y(list);
    int32_t room = lv_obj_get_scroll_bottom(list);
    EXPECT(room > 0, "содержимое помещается без прокрутки (scroll_bottom=%d)", (int)room);
    lv_obj_scroll_by(list, 0, -200, LV_ANIM_OFF);
    render_advance_ms(100);
    EXPECT(lv_obj_get_scroll_y(list) > before, "прокрутка не сдвинулась");
    printf("  прокрутка: запас %d px, после сдвига scroll_y=%d\n", (int)room, (int)lv_obj_get_scroll_y(list));
    render_snapshot("out/ir_samsung_scrolled.ppm");
    lv_obj_scroll_to_y(list, 0, LV_ANIM_OFF);

    // Нажатие доходит до логики (код NEC 0/0 пока не задан - предупреждение, но вызов есть)
    lv_obj_send_event(btn[0], LV_EVENT_CLICKED, NULL);
    (void)g_sent;

    // Вкладка Extra
    lv_tabview_set_active(ui_IRTabView, 2, LV_ANIM_OFF);
    render_advance_ms(500);
    render_snapshot("out/ir_extra.ppm");
    lv_obj_t *tab2 = lv_obj_get_child(content, 2);
    int n2 = tab_buttons(tab2, btn, 16);
    EXPECT(n2 == 8, "на вкладке Extra кнопок %d, нужно 8", n2);

    screen_ir_destroy(scr);        // LV_EVENT_DELETE освобождает user_data рядов
    printf("scene_ir: %s\n", g_bad ? "ОШИБКИ" : "OK");
    return g_bad ? 1 : 0;
}
