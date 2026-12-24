// Хостовый рендер экранов на настоящем LVGL (ТЗ п. 0.6): виртуальный дисплей 280x456 RGB565,
// кадр пишется в PPM, Makefile переводит его в PNG (host/render/ppm2png.py).
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include "harness.h"

static uint16_t s_fb[RENDER_W * RENDER_H];
static uint32_t s_tick_ms;

static uint32_t tick_cb(void) { return s_tick_ms; }

static void flush_cb(lv_display_t *d, const lv_area_t *a, uint8_t *px)
{
    (void)a; (void)px;                       // режим FULL: рисуем прямо в s_fb
    lv_display_flush_ready(d);
}

void render_init(void)
{
    lv_init();
    lv_tick_set_cb(tick_cb);
    lv_display_t *d = lv_display_create(RENDER_W, RENDER_H);
    lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(d, s_fb, NULL, sizeof(s_fb), LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(d, flush_cb);
}

void render_snapshot(const char *path)
{
    for (int i = 0; i < 5; i++) {            // несколько проходов: layout, отложенные draw-задачи
        s_tick_ms += 50;
        lv_timer_handler();
    }
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(2); }
    fprintf(f, "P6\n%d %d\n255\n", RENDER_W, RENDER_H);
    for (int i = 0; i < RENDER_W * RENDER_H; i++) {
        uint16_t p = s_fb[i];
        uint8_t r = (p >> 11) & 0x1F, g = (p >> 5) & 0x3F, b = p & 0x1F;
        uint8_t rgb[3] = { (uint8_t)((r << 3) | (r >> 2)), (uint8_t)((g << 2) | (g >> 4)), (uint8_t)((b << 3) | (b >> 2)) };
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
    printf("render: %s\n", path);
}

void render_advance_ms(uint32_t ms)
{
    while (ms > 0) {
        uint32_t step = ms > 50 ? 50 : ms;
        s_tick_ms += step;
        lv_timer_handler();
        ms -= step;
    }
}

static int s_tx, s_ty;
static bool s_tpressed;
static void touch_read_cb(lv_indev_t *i, lv_indev_data_t *d)
{
    (void)i;
    d->point.x = s_tx; d->point.y = s_ty;
    d->state = s_tpressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}
void render_indev_init(void)
{
    lv_indev_t *in = lv_indev_create();
    lv_indev_set_type(in, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(in, touch_read_cb);
}
void render_touch(int x, int y, bool pressed) { s_tx = x; s_ty = y; s_tpressed = pressed; }
void render_swipe(int x0, int y0, int x1, int y1, int steps)
{
    render_touch(x0, y0, true);
    render_advance_ms(40);
    for (int i = 1; i <= steps; i++) {
        render_touch(x0 + (x1 - x0) * i / steps, y0 + (y1 - y0) * i / steps, true);
        render_advance_ms(20);
    }
    render_touch(x1, y1, false);
    render_advance_ms(600);
}
