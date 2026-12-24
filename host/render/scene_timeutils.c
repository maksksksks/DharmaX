// Сцена: настоящий экран таймера/секундомера (ТЗ п. 3.7)
#include <stdio.h>
#include <string.h>
#include "harness.h"
#include "ui.h"
#include "svc_store.h"
#include "svc_timeutils.h"
#include "screen_timeutils_logic.h"
LV_FONT_DECLARE(lv_font_montserrat_72_digits);
LV_FONT_DECLARE(lv_font_montserrat_56_digits);

void nav_replace_ex(const char *id, lv_screen_load_anim_t a, uint32_t t) { (void)id; (void)a; (void)t; }

// --- заглушки сервиса (его таймеры и esp_timer на хосте не нужны) ---
static int32_t g_remaining;
static int64_t g_elapsed_us;
void svc_timeutils_init(void) {}
bool svc_timer_start(uint32_t s) { if (!s) return false; g_remaining = (int32_t)s; return true; }
void svc_timer_cancel(void) { g_remaining = 0; }
int32_t svc_timer_remaining_sec(void) { return g_remaining; }
static void sw_set(uint8_t st) { stopwatch_state_t s; store_get_stopwatch(&s); s.state = st; store_set_stopwatch(&s); }
void svc_sw_start(void) { stopwatch_state_t s; memset(&s, 0, sizeof(s)); s.state = STORE_SW_RUNNING; store_set_stopwatch(&s); }
void svc_sw_pause(void) { sw_set(STORE_SW_PAUSED); }
void svc_sw_resume(void) { sw_set(STORE_SW_RUNNING); }
void svc_sw_reset(void) { stopwatch_state_t s; memset(&s, 0, sizeof(s)); store_set_stopwatch(&s); g_elapsed_us = 0; }
bool svc_sw_lap(void)
{
    stopwatch_state_t s; store_get_stopwatch(&s);
    if (s.state != STORE_SW_RUNNING) return false;
    if (s.lap_count < STORE_LAPS_MAX) s.lap_ms[s.lap_count++] = (uint32_t)(g_elapsed_us / 1000);
    s.laps_total++;
    store_set_stopwatch(&s);
    return true;
}
int64_t svc_sw_elapsed_us(void) { return g_elapsed_us; }

static int g_bad;
#define EXPECT(c, ...) do { if (!(c)) { g_bad++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static void box(lv_obj_t *o, lv_area_t *a) { lv_obj_update_layout(o); lv_obj_get_coords(o, a); }
static bool overlap(const lv_area_t *a, const lv_area_t *b) { return a->x1 <= b->x2 && b->x1 <= a->x2 && a->y1 <= b->y2 && b->y1 <= a->y2; }
static bool inside_screen(const lv_area_t *a) { return a->x1 >= 0 && a->x2 < 280 && a->y1 >= 50 && a->y2 < 456; }
static void click(lv_obj_t *b) { lv_obj_send_event(b, LV_EVENT_CLICKED, NULL); }

int main(void)
{
    svc_store_init();
    render_init();
    lv_obj_t *scr = screen_timeutils_create();
    lv_screen_load(scr);
    render_snapshot("out/timer_setup.ppm");

    // ---- Таймер ----
    lv_obj_t *row = lv_obj_get_child(ui_TabPageTimer, 0);
    lv_obj_t *cd = lv_obj_get_child(ui_TabPageTimer, 1);
    lv_obj_t *btn_start = lv_obj_get_child(ui_TabPageTimer, 2);
    lv_obj_t *btn_cancel = lv_obj_get_child(ui_TabPageTimer, 3);
    lv_area_t ar[3], ab;
    int32_t rollers_top = 1000, rollers_bottom = -1;
    for (int i = 0; i < 3; i++) {
        lv_obj_t *r = lv_obj_get_child(row, i);
        box(r, &ar[i]);
        printf("  барабан %d: x=%d..%d y=%d..%d (%dx%d)\n", i, ar[i].x1, ar[i].x2, ar[i].y1, ar[i].y2, lv_area_get_width(&ar[i]), lv_area_get_height(&ar[i]));
        EXPECT(lv_area_get_width(&ar[i]) == 84, "ширина барабана %d", lv_area_get_width(&ar[i]));
        EXPECT(inside_screen(&ar[i]), "барабан %d вне экрана", i);
        if (ar[i].y1 < rollers_top) rollers_top = ar[i].y1;
        if (ar[i].y2 > rollers_bottom) rollers_bottom = ar[i].y2;
        EXPECT(lv_obj_get_style_border_width(r, LV_PART_MAIN) == 0 && lv_obj_get_style_outline_width(r, LV_PART_MAIN) == 0, "у барабана %d осталась обводка", i);
    }
    EXPECT(ar[0].x2 < ar[1].x1 && ar[1].x2 < ar[2].x1, "барабаны перекрываются");
    EXPECT(ar[2].x2 - ar[0].x1 + 1 <= 252, "три барабана шире 252 px");
    box(btn_start, &ab);
    printf("  кнопка Старт: %dx%d, y=%d..%d, до барабанов %d px\n", lv_area_get_width(&ab), lv_area_get_height(&ab), ab.y1, ab.y2, ab.y1 - rollers_bottom - 1);
    EXPECT(lv_area_get_width(&ab) == 200 && lv_area_get_height(&ab) == 72, "кнопка Старт не 200x72");
    EXPECT(inside_screen(&ab), "кнопка Старт вне экрана");
    EXPECT(ab.y1 - rollers_bottom - 1 >= 16, "зазор барабаны-кнопка < 16");

    lv_roller_set_selected(lv_obj_get_child(row, 0), 1, LV_ANIM_OFF);
    lv_roller_set_selected(lv_obj_get_child(row, 1), 5, LV_ANIM_OFF);
    lv_roller_set_selected(lv_obj_get_child(row, 2), 30, LV_ANIM_OFF);
    click(btn_start);                                  // 1:05:30
    render_advance_ms(100);
    render_snapshot("out/timer_running.ppm");
    EXPECT(strcmp(lv_label_get_text(cd), "01:05:30") == 0, "обратный отсчёт '%s'", lv_label_get_text(cd));
    EXPECT(lv_obj_get_style_text_font(cd, LV_PART_MAIN) == &lv_font_montserrat_48, "отсчёт не 48 px");
    lv_area_t ac; box(cd, &ac);
    printf("  отсчёт: x=%d..%d (центр %d)\n", ac.x1, ac.x2, (ac.x1 + ac.x2) / 2);
    EXPECT(abs((ac.x1 + ac.x2 + 1) / 2 - 140) <= 1 && lv_obj_get_style_text_align(cd, LV_PART_MAIN) == LV_TEXT_ALIGN_CENTER, "отсчёт не по центру");
    EXPECT(!lv_obj_has_flag(btn_cancel, LV_OBJ_FLAG_HIDDEN) && lv_obj_has_flag(btn_start, LV_OBJ_FLAG_HIDDEN), "Отмена/Старт не переключились");
    box(btn_cancel, &ab);
    EXPECT(lv_area_get_width(&ab) == 200 && lv_area_get_height(&ab) == 72 && inside_screen(&ab), "кнопка Отмена");
    click(btn_cancel);

    // ---- Секундомер ----
    lv_tabview_set_active(ui_TabView2, 1, LV_ANIM_OFF);
    render_advance_ms(600);
    lv_obj_t *hh = lv_obj_get_child(ui_TabPageStopwatch, 0), *ss = lv_obj_get_child(ui_TabPageStopwatch, 1);
    lv_obj_t *bl = lv_obj_get_child(ui_TabPageStopwatch, 2), *br = lv_obj_get_child(ui_TabPageStopwatch, 3);
    lv_obj_t *laps = lv_obj_get_child(ui_TabPageStopwatch, 4);
    render_snapshot("out/stopwatch_idle.ppm");
    EXPECT(lv_obj_get_style_text_font(hh, LV_PART_MAIN) == &lv_font_montserrat_72_digits, "hh:mm не 72");
    EXPECT(lv_obj_get_style_text_font(ss, LV_PART_MAIN) == &lv_font_montserrat_56_digits, "ss.ms не 56");

    g_elapsed_us = 3723456000LL;                         // 1:02:03.456
    click(br);                                           // старт
    for (int i = 0; i < 3; i++) { g_elapsed_us += 1500000; click(bl); }   // три круга
    render_advance_ms(200);
    render_snapshot("out/stopwatch_running.ppm");
    EXPECT(strcmp(lv_label_get_text(hh), "01:02") == 0 && strcmp(lv_label_get_text(ss), "07.956") == 0, "время '%s' '%s'", lv_label_get_text(hh), lv_label_get_text(ss));

    lv_area_t a_hh, a_ss, a_l, a_r, a_laps;
    box(hh, &a_hh); box(ss, &a_ss); box(bl, &a_l); box(br, &a_r); box(laps, &a_laps);
    printf("  hh:mm %dx%d y=%d..%d | ss.ms %dx%d y=%d..%d | кнопки y=%d..%d | круги y=%d..%d (h=%d)\n",
           lv_area_get_width(&a_hh), lv_area_get_height(&a_hh), a_hh.y1, a_hh.y2, lv_area_get_width(&a_ss), lv_area_get_height(&a_ss), a_ss.y1, a_ss.y2,
           a_l.y1, a_l.y2, a_laps.y1, a_laps.y2, lv_area_get_height(&a_laps));
    EXPECT(lv_area_get_width(&a_l) == 130 && lv_area_get_width(&a_r) == 130 && lv_area_get_height(&a_l) == 72, "пара не 130x72");
    EXPECT(a_r.x1 - a_l.x2 - 1 >= 8, "зазор пары %d", a_r.x1 - a_l.x2 - 1);
    const lv_area_t *all[] = { &a_hh, &a_ss, &a_l, &a_r, &a_laps };
    const char *nm[] = { "hh:mm", "ss.ms", "Круг", "Пауза", "круги" };
    for (int i = 0; i < 5; i++) {
        EXPECT(inside_screen(all[i]), "%s вне экрана", nm[i]);
        for (int j = i + 1; j < 5; j++) {
            if (i == 2 && j == 3) continue;              // пара кнопок рядом - проверено зазором
            EXPECT(!overlap(all[i], all[j]), "%s и %s перекрываются", nm[i], nm[j]);
        }
    }
    EXPECT(lv_area_get_height(&a_laps) > 130, "список кругов не вырос (%d)", lv_area_get_height(&a_laps));
    EXPECT(lv_obj_get_child_count(laps) == 3, "кругов в списке %d", (int)lv_obj_get_child_count(laps));
    EXPECT(lv_obj_get_style_text_font(lv_obj_get_child(laps, 0), LV_PART_MAIN) == &lv_font_montserrat_20, "круг не 20 px");

    click(br);                                           // пауза: Сброс | Старт
    render_snapshot("out/stopwatch_paused.ppm");
    box(bl, &a_l); box(br, &a_r);
    EXPECT(lv_area_get_width(&a_l) == 130 && lv_area_get_width(&a_r) == 130, "пара на паузе не 130 px");
    click(bl);                                           // сброс -> одна кнопка 200
    box(br, &a_r);
    EXPECT(lv_area_get_width(&a_r) == 200 && lv_area_get_height(&a_r) == 72, "кнопка в покое не 200x72");

    screen_timeutils_destroy(scr);
    printf("scene_timeutils: %s\n", g_bad ? "ОШИБКИ" : "OK");
    return g_bad ? 1 : 0;
}
