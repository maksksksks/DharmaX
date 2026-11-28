#include "month_grid.h"

#include <stdio.h>
#include <string.h>

#include "ui.h"

LV_FONT_DECLARE(lv_font_montserrat_26_cyrillic);
LV_FONT_DECLARE(lv_font_montserrat_14_cyrillic);

#define HEADER_H      64
#define WEEKDAY_H     30
#define BOTTOM_PAD    12
#define ROWS          6
#define COLS          7
#define TODAY_D       34      // диаметр кружка "сегодня"
#define DOT_D         6

static const char *const MONTHS[12] = {
    "Январь", "Февраль", "Март", "Апрель", "Май", "Июнь",
    "Июль", "Август", "Сентябрь", "Октябрь", "Ноябрь", "Декабрь"
};
static const char *const WEEKDAYS[COLS] = { "Пн", "Вт", "Ср", "Чт", "Пт", "Сб", "Вс" };
static const char *const DAYS[31] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15", "16",
    "17", "18", "19", "20", "21", "22", "23", "24", "25", "26", "27", "28", "29", "30", "31"
};

typedef struct {
    int16_t year;
    int8_t month;                 // 1..12
    int16_t t_year;
    int8_t t_month, t_day;        // сегодня; t_day = 0 - не выделять
    uint32_t marks;
    char title[24];               // "Ноябрь 2026" - буфер живёт вместе с объектом
} grid_t;

// ---------------------------------------------------------------------------
// Календарная арифметика (чистые целые, без mktime и часовых поясов)
// ---------------------------------------------------------------------------
static int days_in_month(int y, int m)
{
    static const uint8_t d[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
    return d[m - 1];
}

// День недели 1-го числа, пн = 0 (алгоритм Сакамото)
static int first_weekday_mon0(int y, int m)
{
    static const int t[12] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
    if (m < 3) y -= 1;
    int sun0 = (y + y / 4 - y / 100 + y / 400 + t[m - 1] + 1) % 7;   // 0 = воскресенье
    return (sun0 + 6) % 7;
}

static void update_title(grid_t *g)
{
    snprintf(g->title, sizeof(g->title), "%s %d", MONTHS[g->month - 1], (int)g->year);
}

// ---------------------------------------------------------------------------
// Рисование
// ---------------------------------------------------------------------------
static void draw_text(lv_layer_t *layer, const char *text, const lv_font_t *font, lv_color_t color,
                      int32_t x, int32_t y, int32_t w, int32_t h)
{
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.text = text;                 // статическая строка: text_local = 0, копирования нет
    d.font = font;
    d.color = color;
    d.align = LV_TEXT_ALIGN_CENTER;
    lv_area_t a;
    a.x1 = x;
    a.x2 = x + w - 1;
    a.y1 = y + (h - lv_font_get_line_height(font)) / 2;     // по центру ячейки по вертикали
    a.y2 = a.y1 + lv_font_get_line_height(font);
    lv_draw_label(layer, &d, &a);
}

static void draw_circle(lv_layer_t *layer, lv_color_t color, int32_t cx, int32_t cy, int32_t d)
{
    lv_draw_rect_dsc_t r;
    lv_draw_rect_dsc_init(&r);
    r.bg_color = color;
    r.bg_opa = LV_OPA_COVER;
    r.radius = LV_RADIUS_CIRCLE;
    lv_area_t a = { cx - d / 2, cy - d / 2, cx - d / 2 + d - 1, cy - d / 2 + d - 1 };
    lv_draw_rect(layer, &r, &a);
}

static void draw_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target_obj(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    grid_t *g = (grid_t *)lv_obj_get_user_data(obj);
    if (!g) return;

    lv_area_t box;
    lv_obj_get_coords(obj, &box);
    const int32_t W = lv_area_get_width(&box);
    const int32_t H = lv_area_get_height(&box);
    const int32_t cw = W / COLS;
    const int32_t x0 = box.x1 + (W - cw * COLS) / 2;
    const int32_t rh = (H - HEADER_H - WEEKDAY_H - BOTTOM_PAD) / ROWS;
    const lv_font_t *big = &lv_font_montserrat_26_cyrillic;
    const lv_font_t *small = &lv_font_montserrat_14_cyrillic;
    const lv_font_t *num = &lv_font_montserrat_20;

    const lv_color_t c_text = lv_color_hex(UI_COLOR_TEXT_PRIMARY);
    const lv_color_t c_dim = lv_color_hex(UI_COLOR_TEXT_SECONDARY);
    const lv_color_t c_acc = lv_color_hex(UI_COLOR_ACCENT);

    // Заголовок: стрелки по краям, месяц и год по центру
    draw_text(layer, "<", big, c_acc, box.x1, box.y1, W / 4, HEADER_H);
    draw_text(layer, ">", big, c_acc, box.x1 + W - W / 4, box.y1, W / 4, HEADER_H);
    draw_text(layer, g->title, big, c_text, box.x1, box.y1, W, HEADER_H);   // на всю ширину: иначе длинный месяц переносится

    // Дни недели
    for (int c = 0; c < COLS; c++) {
        draw_text(layer, WEEKDAYS[c], small, c_dim, x0 + c * cw, box.y1 + HEADER_H, cw, WEEKDAY_H);
    }

    // Сетка
    const int first = first_weekday_mon0(g->year, g->month);
    const int ndays = days_in_month(g->year, g->month);
    const bool is_today_month = (g->t_day > 0 && g->t_year == g->year && g->t_month == g->month);
    const int32_t gy = box.y1 + HEADER_H + WEEKDAY_H;

    for (int d = 1; d <= ndays; d++) {
        const int idx = first + d - 1;
        const int col = idx % COLS;
        const int row = idx / COLS;
        const int32_t cx = x0 + col * cw;
        const int32_t cy = gy + row * rh;
        const bool today = is_today_month && d == g->t_day;

        if (today) draw_circle(layer, c_acc, cx + cw / 2, cy + rh / 2, TODAY_D);
        draw_text(layer, DAYS[d - 1], num,
                  today ? lv_color_hex(UI_COLOR_BG) : (col >= 5 ? c_dim : c_text),
                  cx, cy, cw, rh);
        if (g->marks & (1u << (d - 1))) {
            draw_circle(layer, today ? lv_color_hex(UI_COLOR_BG) : c_acc,
                        cx + cw / 2, cy + rh / 2 + TODAY_D / 2 - 1, DOT_D);
        }
    }
}

// ---------------------------------------------------------------------------
// Ввод и жизненный цикл
// ---------------------------------------------------------------------------
static void shift_month(lv_obj_t *obj, grid_t *g, int delta)
{
    int m = g->month + delta;
    int y = g->year;
    if (m < 1) { m = 12; y--; }
    if (m > 12) { m = 1; y++; }
    g->month = (int8_t)m;
    g->year = (int16_t)y;
    g->marks = 0;                          // метки прежнего месяца недействительны до пересчёта
    update_title(g);
    lv_obj_invalidate(obj);
    lv_obj_send_event(obj, LV_EVENT_VALUE_CHANGED, NULL);
}

static void click_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target_obj(e);
    grid_t *g = (grid_t *)lv_obj_get_user_data(obj);
    lv_indev_t *indev = lv_indev_active();
    if (!g || !indev) return;

    lv_point_t p;
    lv_indev_get_point(indev, &p);
    lv_area_t box;
    lv_obj_get_coords(obj, &box);
    const int32_t x = p.x - box.x1;
    const int32_t y = p.y - box.y1;
    const int32_t W = lv_area_get_width(&box);
    if (y >= HEADER_H) return;             // клики по сетке ничего не делают

    if (x < W / 4) {
        shift_month(obj, g, -1);
    } else if (x >= W - W / 4) {
        shift_month(obj, g, +1);
    } else if (g->t_day > 0 && (g->t_year != g->year || g->t_month != g->month)) {
        g->year = g->t_year;
        g->month = g->t_month;
        g->marks = 0;
        update_title(g);
        lv_obj_invalidate(obj);
        lv_obj_send_event(obj, LV_EVENT_VALUE_CHANGED, NULL);
    }
}

static void delete_cb(lv_event_t *e)
{
    grid_t *g = (grid_t *)lv_obj_get_user_data(lv_event_get_target_obj(e));
    lv_free(g);
}

lv_obj_t *month_grid_create(lv_obj_t *parent)
{
    grid_t *g = lv_malloc_zeroed(sizeof(grid_t));
    if (!g) return NULL;
    g->year = 1970;
    g->month = 1;
    update_title(g);

    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_set_user_data(obj, g);
    lv_obj_add_event_cb(obj, draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_event_cb(obj, click_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(obj, delete_cb, LV_EVENT_DELETE, NULL);
    return obj;
}

void month_grid_show(lv_obj_t *obj, int year, int month)
{
    grid_t *g = obj ? (grid_t *)lv_obj_get_user_data(obj) : NULL;
    if (!g || month < 1 || month > 12) return;
    g->year = (int16_t)year;
    g->month = (int8_t)month;
    update_title(g);
    lv_obj_invalidate(obj);
}

void month_grid_get_shown(lv_obj_t *obj, int *year, int *month)
{
    grid_t *g = obj ? (grid_t *)lv_obj_get_user_data(obj) : NULL;
    if (!g) return;
    if (year) *year = g->year;
    if (month) *month = g->month;
}

void month_grid_set_today(lv_obj_t *obj, int year, int month, int day)
{
    grid_t *g = obj ? (grid_t *)lv_obj_get_user_data(obj) : NULL;
    if (!g) return;
    g->t_year = (int16_t)year;
    g->t_month = (int8_t)month;
    g->t_day = (int8_t)day;
    lv_obj_invalidate(obj);
}

void month_grid_set_marks(lv_obj_t *obj, uint32_t mask)
{
    grid_t *g = obj ? (grid_t *)lv_obj_get_user_data(obj) : NULL;
    if (!g || g->marks == mask) return;
    g->marks = mask;
    lv_obj_invalidate(obj);
}
