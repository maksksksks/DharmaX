#include "weather_table.h"

#include <string.h>

#include "ui_theme.h"
#include "weather_text.h"

LV_FONT_DECLARE(lv_font_montserrat_14_cyrillic);
LV_FONT_DECLARE(lv_font_montserrat_20_cyrillic);

// Колонки: время суток 76, температура 52, ощущается 52, осадки 52, ветер 36; поля по 6 px
#define COLS 5
static const int16_t COL_X[COLS] = { 6, 82, 134, 186, 238 };
static const int16_t COL_W[COLS] = { 76, 52, 52, 52, 36 };
static const char *const HEADERS[COLS] = { "Время", "Темп.", "Ощущ.", "Осад", "Ветер" };

#define HEADER_H 26
#define ROW_H    72
#define ROWS     4

typedef struct {
    uint8_t rows;                          // сколько строк рисовать (parts_count)
    weather_part_view_t row[ROWS];
} table_data_t;                            // ~ 4 * 60 байт, одна аллокация на весь срок жизни объекта

static void draw_text(lv_layer_t *layer, const lv_font_t *font, uint32_t color, const char *text,
                      int32_t cx, int32_t cw, int32_t y, lv_text_align_t align)
{
    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.text = text;                          // статическая строка или буфер table_data_t: живёт дольше кадра
    d.text_local = 0;
    d.font = font;
    d.color = lv_color_hex(color);
    d.align = align;
    lv_area_t a = { cx, y, cx + cw - 1, y + lv_font_get_line_height(font) };
    lv_draw_label(layer, &d, &a);
}

static void draw_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target_obj(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    const table_data_t *t = (const table_data_t *)lv_obj_get_user_data(obj);
    lv_area_t box;
    lv_obj_get_coords(obj, &box);
    const int32_t ox = box.x1, oy = box.y1;
    const lv_font_t *f14 = &lv_font_montserrat_14_cyrillic;
    const lv_font_t *f20 = &lv_font_montserrat_20_cyrillic;
    const int32_t h14 = lv_font_get_line_height(f14);

    // Заголовок колонок
    for (int c = 0; c < COLS; c++) {
        // Последняя колонка (36 px) уже слова «Ветер»: область шире колонки, иначе слово переносится по буквам
        int32_t x = c == COLS - 1 ? COL_X[c] - 6 : COL_X[c] - 2;                // последняя: 232..279, центр 256
        if (c == COLS - 2) x -= 4;                                              // «Осад» чуть левее, чтобы не касаться «Ветер»
        const int32_t w = c == COLS - 1 ? WEATHER_TABLE_W - COL_X[c] + 6 - 2 : COL_W[c] + 4;
        draw_text(layer, f14, UI_COLOR_TEXT_DISABLED, HEADERS[c], ox + x, w,
                  oy + (HEADER_H - h14) / 2, c == 0 ? LV_TEXT_ALIGN_LEFT : LV_TEXT_ALIGN_CENTER);
    }

    if (t == NULL) return;
    lv_draw_rect_dsc_t line;
    lv_draw_rect_dsc_init(&line);
    line.bg_opa = LV_OPA_COVER;
    line.bg_color = lv_color_hex(UI_COLOR_BORDER);

    for (int r = 0; r < t->rows && r < ROWS; r++) {
        const weather_part_view_t *v = &t->row[r];
        const int32_t y0 = oy + HEADER_H + 4 + r * ROW_H;

        lv_area_t sep = { ox + 6, y0 - 2, ox + WEATHER_TABLE_W - 7, y0 - 2 };          // тонкая линия над строкой
        lv_draw_rect(layer, &line, &sep);

        // 1: время суток + короткое условие под ним
        // область шире колонки на 6 px (условие "Дожд/снег" = 79 px): справа до текста температуры остаётся запас
        draw_text(layer, f14, UI_COLOR_TEXT_PRIMARY, v->part, ox + COL_X[0], COL_W[0] + 6, y0 + 14, LV_TEXT_ALIGN_LEFT);
        draw_text(layer, f14, UI_COLOR_ACCENT, v->cond, ox + COL_X[0], COL_W[0] + 6, y0 + 14 + h14 + 2, LV_TEXT_ALIGN_LEFT);
        // 2: температура (20)
        draw_text(layer, f20, UI_COLOR_TEXT_PRIMARY, v->temp, ox + COL_X[1] - 2, COL_W[1] + 4,
                  y0 + (ROW_H - lv_font_get_line_height(f20)) / 2 - 2, LV_TEXT_ALIGN_CENTER);
        // 3: ощущается
        draw_text(layer, f14, UI_COLOR_TEXT_SECONDARY, v->feels, ox + COL_X[2] - 2, COL_W[2] + 4,
                  y0 + (ROW_H - h14) / 2 - 2, LV_TEXT_ALIGN_CENTER);
        // 4: осадки: мм и ниже вероятность
        draw_text(layer, f14, UI_COLOR_TEXT_PRIMARY, v->prec_mm, ox + COL_X[3] - 2, COL_W[3] + 4, y0 + 20, LV_TEXT_ALIGN_CENTER);
        draw_text(layer, f14, UI_COLOR_TEXT_SECONDARY, v->prec_pct, ox + COL_X[3] - 2, COL_W[3] + 4, y0 + 20 + h14 + 2, LV_TEXT_ALIGN_CENTER);
        // 5: ветер
        draw_text(layer, f14, UI_COLOR_TEXT_PRIMARY, v->wind, ox + COL_X[4], WEATHER_TABLE_W - 6 - COL_X[4] + 4,
                  y0 + (ROW_H - h14) / 2 - 2, LV_TEXT_ALIGN_CENTER);
    }
}

static void delete_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target_obj(e);
    void *d = lv_obj_get_user_data(obj);
    if (d) lv_free(d);
    lv_obj_set_user_data(obj, NULL);
}

lv_obj_t *weather_table_create(lv_obj_t *parent)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, WEATHER_TABLE_W, WEATHER_TABLE_H);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    table_data_t *t = lv_malloc(sizeof(*t));
    memset(t, 0, sizeof(*t));
    lv_obj_set_user_data(obj, t);
    lv_obj_add_event_cb(obj, draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_event_cb(obj, delete_cb, LV_EVENT_DELETE, NULL);
    return obj;
}

void weather_table_set(lv_obj_t *obj, const weather_report_t *r)
{
    table_data_t *t = (table_data_t *)lv_obj_get_user_data(obj);
    if (t == NULL) return;

    table_data_t fresh;
    memset(&fresh, 0, sizeof(fresh));
    if (r != NULL) {
        fresh.rows = r->parts_count < ROWS ? r->parts_count : ROWS;
        for (int i = 0; i < fresh.rows; i++) weather_format_part(&r->parts[i], &fresh.row[i]);
    }
    if (memcmp(t, &fresh, sizeof(fresh)) == 0) return;      // ничего не изменилось - не перерисовываем
    memcpy(t, &fresh, sizeof(fresh));
    lv_obj_invalidate(obj);
}
