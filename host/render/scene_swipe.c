// Воспроизведение: можно ли свайпом уйти с экрана «Система» (настоящий индев LVGL)
#include <stdio.h>
#include <string.h>
#include "harness.h"
#include "ui.h"
#include "system_format.h"
#include "screen_system_logic.h"

static char g_nav[16]; static int g_nav_anim;
void nav_replace_ex(const char *id, lv_screen_load_anim_t a, uint32_t t) { (void)t; strlcpy(g_nav, id, sizeof(g_nav)); g_nav_anim = a; }
void system_info_sensor_start(void) {}
void system_info_sensor_stop(void) {}
void system_info_collect(sys_info_t *i) { memset(i, 0, sizeof(*i)); strcpy(i->chip_model, "ESP32-S3"); i->cores = 2; i->psram_total = 8u << 20; }

static lv_obj_t *find_list(void)
{
    for (uint32_t i = 0; i < lv_obj_get_child_count(ui_ScreenSystem); i++) {
        lv_obj_t *o = lv_obj_get_child(ui_ScreenSystem, i);
        if (lv_obj_get_child_count(o) > 10) return o;
    }
    return NULL;
}

static int g_bad;
static void run(const char *name, int x0, int y0, int x1, int y1, const char *want, int scroll_y)
{
    g_nav[0] = 0;
    lv_obj_t *list = find_list();
    lv_obj_scroll_to_y(list, scroll_y, LV_ANIM_OFF);
    render_advance_ms(100);
    g_nav[0] = 0;
    int32_t before = lv_obj_get_scroll_y(list);
    render_swipe(x0, y0, x1, y1, 8);
    int32_t after = lv_obj_get_scroll_y(list);
    int ok = want ? strcmp(g_nav, want) == 0 : g_nav[0] == 0;
    printf("  %-34s scroll %4d -> %4d, переход: '%s' %s\n", name, (int)before, (int)after, g_nav, ok ? "OK" : "НЕВЕРНО");
    if (!ok) g_bad++;
}

int main(void)
{
    render_init();
    render_indev_init();
    lv_obj_t *scr = screen_system_create();
    lv_screen_load(scr);
    render_advance_ms(200);
    lv_obj_t *list = find_list();
    int32_t room = lv_obj_get_scroll_bottom(list);
    printf("запас прокрутки: %d px\n", (int)room);

    run("влево (на метках)",           230, 250,  40, 250, "settings", 0);
    run("вправо (на метках)",           40, 250, 230, 250, "sd", 0);
    run("влево с наклоном 20 px",      230, 250,  40, 270, "settings", 0);
    run("вправо с наклоном 25 px",      40, 250, 230, 225, "sd", room / 2);
    run("вверх в середине списка",     140, 380, 140, 120, NULL, room / 2);
    run("вниз в середине списка",      140, 150, 140, 400, NULL, room / 2);
    run("вверх: вытянуть за низ списка", 140, 380, 140, 200, "notify", room);
    run("вниз: вытянуть за верх списка", 140, 150, 140, 330, "weather", 0);
    run("короткий вниз у верха (шум)", 140, 200, 140, 215, NULL, 0);
    printf("scene_swipe: %s\n", g_bad ? "ОШИБКИ" : "OK");
    return g_bad ? 1 : 0;
}
