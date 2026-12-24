// Сцена: настоящий screen_phone_logic.c + настоящий svc_store (ТЗ п. 3.6)
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "harness.h"
#include "ui.h"
#include "app_events.h"
#include "app_ui_lock.h"
#include "svc_store.h"
#include "screen_phone_logic.h"

// --- заглушки окружения прошивки ---
void nav_replace_ex(const char *id, lv_screen_load_anim_t a, uint32_t t) { (void)id; (void)a; (void)t; }
bool app_ui_lock(int ms) { (void)ms; return true; }
void app_ui_unlock(void) {}
void send_action_to_phone(uint8_t c) { printf("  action -> 0x%02X\n", c); }
esp_err_t app_evt_subscribe(app_evt_sub_t *s, int32_t id, esp_event_handler_t cb, void *arg) { s->id = id; s->inst = (void *)1; (void)cb; (void)arg; return ESP_OK; }
void app_evt_unsubscribe(app_evt_sub_t *s) { s->inst = NULL; }

static int g_bad;
#define EXPECT(c, ...) do { if (!(c)) { g_bad++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

typedef struct { int cx, cy, r; } circle_t;

// Круглые кнопки = дочерние lv_button экрана
static int collect_buttons(lv_obj_t *scr, circle_t *out, int max)
{
    int n = 0;
    for (uint32_t i = 0; i < lv_obj_get_child_count(scr) && n < max; i++) {
        lv_obj_t *o = lv_obj_get_child(scr, i);
        if (!lv_obj_check_type(o, &lv_button_class)) continue;
        lv_area_t a;
        lv_obj_get_coords(o, &a);
        out[n].r = lv_area_get_width(&a) / 2;
        out[n].cx = a.x1 + out[n].r;
        out[n].cy = a.y1 + lv_area_get_height(&a) / 2;
        n++;
    }
    return n;
}

static void check_layout(lv_obj_t *scr)
{
    circle_t c[8];
    int n = collect_buttons(scr, c, 8);
    EXPECT(n == 7, "ожидалось 7 кнопок, найдено %d", n);
    for (int i = 0; i < n; i++) {
        printf("  кнопка %d: центр (%d,%d) d=%d\n", i, c[i].cx, c[i].cy, c[i].r * 2);
        EXPECT(c[i].cx - c[i].r >= 0 && c[i].cx + c[i].r <= RENDER_W, "кнопка %d выходит за экран по X", i);
        EXPECT(c[i].cy - c[i].r >= 0 && c[i].cy + c[i].r <= RENDER_H, "кнопка %d выходит за экран по Y", i);
        for (int j = i + 1; j < n; j++) {
            double d = hypot(c[i].cx - c[j].cx, c[i].cy - c[j].cy);
            double gap = d - c[i].r - c[j].r;
            if (gap < 4.0) { g_bad++; printf("FAIL: зазор кнопок %d-%d = %.1f px < 4\n", i, j, gap); }
        }
    }
    // Play ровно в центре квадрата 160 px: вершины на +-80 по обеим осям
    const circle_t *play = NULL;
    for (int i = 0; i < n; i++) if (c[i].r == 52) play = &c[i];
    EXPECT(play != NULL, "Play (d=104) не найдена");
    if (play) {
        int corners = 0;
        for (int i = 0; i < n; i++)
            if (abs(abs(c[i].cx - play->cx) - 80) <= 0 && abs(abs(c[i].cy - play->cy) - 80) <= 0) corners++;
        EXPECT(corners == 4, "вершин квадрата 160 px вокруг Play: %d (нужно 4)", corners);
    }
    // Кнопки не заходят на текстовые метки и бар
    for (uint32_t i = 0; i < lv_obj_get_child_count(scr); i++) {
        lv_obj_t *o = lv_obj_get_child(scr, i);
        if (lv_obj_check_type(o, &lv_button_class)) continue;
        lv_area_t a; lv_obj_get_coords(o, &a);
        for (int k = 0; k < n; k++) {
            int cx = c[k].cx, cy = c[k].cy, r = c[k].r;
            int nx = cx < a.x1 ? a.x1 : (cx > a.x2 ? a.x2 : cx);
            int ny = cy < a.y1 ? a.y1 : (cy > a.y2 ? a.y2 : cy);
            if (hypot(cx - nx, cy - ny) < r) { g_bad++; printf("FAIL: кнопка %d перекрывает объект %u (%d..%d, %d..%d)\n", k, (unsigned)i, a.x1, a.x2, a.y1, a.y2); }
        }
    }
}

int main(void)
{
    svc_store_init();
    render_init();

    media_data_t m;
    memset(&m, 0, sizeof(m));
    strcpy(m.title, "Bohemian Rhapsody");
    strcpy(m.artist, "Queen");
    m.position_sec = 125; m.duration_sec = 354; m.is_playing = true;
    store_set_media(&m);

    lv_obj_t *scr = screen_phone_create();
    lv_screen_load(scr);
    render_snapshot("out/phone_playing_t0.ppm");
    check_layout(scr);

    // Позиция идёт сама: через 5 с на экране 2:10 (без новых пакетов)
    render_advance_ms(5000);
    render_snapshot("out/phone_playing_t5.ppm");

    screen_phone_destroy(scr);

    // Пауза: позиция стоит, таймер остановлен
    m.is_playing = false; m.position_sec = 61;
    store_set_media(&m);
    scr = screen_phone_create();
    lv_screen_load(scr);
    render_snapshot("out/phone_paused_t0.ppm");
    render_advance_ms(10000);
    render_snapshot("out/phone_paused_t10.ppm");     // должен совпасть с t0 (1:01)
    screen_phone_destroy(scr);

    printf("scene_phone: %s\n", g_bad ? "ОШИБКИ" : "OK");
    return g_bad ? 1 : 0;
}
