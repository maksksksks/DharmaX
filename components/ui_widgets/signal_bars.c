#include "signal_bars.h"

#include <stdio.h>
#include <string.h>

#include "ui_theme.h"

LV_FONT_DECLARE(lv_font_montserrat_14_cyrillic);

#define BAR_COUNT 4
#define BAR_W     6
#define BAR_GAP   3
#define TEXT_GAP  6
static const uint8_t BAR_H[BAR_COUNT] = { 5, 9, 13, 17 };

// Состояние в user_data: бит 9 - связь есть, биты 0..8 - signal + 1 (0 = неизвестно, т.е. -1)
static uintptr_t encode(bool link, int signal)
{
    if (signal < -1) signal = -1;
    if (signal > 100) signal = 100;
    return ((link ? 1u : 0u) << 9) | (uintptr_t)(signal + 1);
}
static bool dec_link(uintptr_t s) { return (s >> 9) & 1u; }
static int dec_signal(uintptr_t s) { return (int)(s & 0x1FFu) - 1; }

int signal_bars_active_count(bool link, int signal_percent)
{
    if (!link || signal_percent <= 0) return 0;
    int n = (signal_percent + 24) / 25;           // ceil(signal / 25)
    return n > BAR_COUNT ? BAR_COUNT : n;
}

// Ширина строки по публичному API шрифта (lv_text_get_width в LVGL 9.5 приватный). Строки короткие:
// ASCII, "?" и "—" (3 байта UTF-8), поэтому декодирование минимальное.
static int32_t text_width(const char *s, const lv_font_t *font)
{
    int32_t w = 0;
    while (*s) {
        uint32_t cp = (uint8_t)*s++;
        if (cp >= 0xE0 && s[0] && s[1]) { cp = ((cp & 0x0F) << 12) | (((uint8_t)s[0] & 0x3F) << 6) | ((uint8_t)s[1] & 0x3F); s += 2; }
        else if (cp >= 0xC0 && s[0])    { cp = ((cp & 0x1F) << 6) | ((uint8_t)s[0] & 0x3F); s += 1; }
        w += lv_font_get_glyph_width(font, cp, 0);
    }
    return w;
}

static void draw_cb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target_obj(e);
    lv_layer_t *layer = lv_event_get_layer(e);
    const uintptr_t st = (uintptr_t)lv_obj_get_user_data(obj);
    const bool link = dec_link(st);
    const int sig = dec_signal(st);
    const int active = signal_bars_active_count(link, sig);

    // Текст: статические строки для значений приложения (0/25/50/75/100), иначе копия в draw-задаче
    static const char *const PCT[5] = { "0%", "25%", "50%", "75%", "100%" };
    char odd[8];
    const char *text;
    bool local = false;
    if (!link) text = "\xE2\x80\x94";                         // "—"
    else if (sig < 0) text = "?";
    else if (sig % 25 == 0) text = PCT[sig / 25];
    else { snprintf(odd, sizeof(odd), "%d%%", sig); text = odd; local = true; }

    const lv_font_t *font = &lv_font_montserrat_14_cyrillic;
    lv_area_t box;
    lv_obj_get_coords(obj, &box);
    const int32_t W = lv_area_get_width(&box);
    const int32_t H = lv_area_get_height(&box);

    const int32_t bars_w = BAR_COUNT * BAR_W + (BAR_COUNT - 1) * BAR_GAP;     // 33
    const int32_t text_w = text_width(text, font);
    const int32_t x0 = box.x1 + (W - (bars_w + TEXT_GAP + text_w)) / 2;       // группа по центру объекта
    const int32_t bottom = box.y2;                                            // столбики выровнены по нижней границе

    lv_draw_rect_dsc_t r;
    lv_draw_rect_dsc_init(&r);
    r.bg_opa = LV_OPA_COVER;
    r.radius = 1;
    for (int i = 0; i < BAR_COUNT; i++) {
        r.bg_color = lv_color_hex(i < active ? UI_COLOR_ACCENT : UI_COLOR_SURFACE_ALT);
        const int32_t bx = x0 + i * (BAR_W + BAR_GAP);
        lv_area_t a = { bx, bottom - BAR_H[i] + 1, bx + BAR_W - 1, bottom };
        lv_draw_rect(layer, &r, &a);
    }

    lv_draw_label_dsc_t d;
    lv_draw_label_dsc_init(&d);
    d.text = text;
    d.text_local = local;
    d.font = font;
    d.color = lv_color_hex(link ? UI_COLOR_TEXT_SECONDARY : UI_COLOR_TEXT_DISABLED);
    const int32_t tx = x0 + bars_w + TEXT_GAP;
    lv_area_t ta = { tx, box.y1 + (H - lv_font_get_line_height(font)) / 2, tx + text_w, 0 };
    ta.y2 = ta.y1 + lv_font_get_line_height(font);
    lv_draw_label(layer, &d, &ta);
}

lv_obj_t *signal_bars_create(lv_obj_t *parent)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, SIGNAL_BARS_W, SIGNAL_BARS_H);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_user_data(obj, (void *)encode(false, -1));
    lv_obj_add_event_cb(obj, draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    return obj;
}

void signal_bars_set(lv_obj_t *obj, bool link, int signal_percent)
{
    if (obj == NULL) return;
    const uintptr_t st = encode(link, signal_percent);
    if ((uintptr_t)lv_obj_get_user_data(obj) == st) return;     // ничего не изменилось - не перерисовываем
    lv_obj_set_user_data(obj, (void *)st);
    lv_obj_invalidate(obj);
}
