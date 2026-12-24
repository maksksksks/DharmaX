// Сцена: настоящий ui_ScreenHome.c + виджет signal_bars в разных состояниях (ТЗ п. 3.1)
#include <stdio.h>
#include "harness.h"
#include "ui.h"
#include "signal_bars.h"

// Заглушка навигатора: экран только рисуем
void nav_replace_ex(const char *id, lv_screen_load_anim_t a, uint32_t t) { (void)id; (void)a; (void)t; }

static void fill_clock(void)
{
    lv_label_set_text(ui_Label5, "14");
    lv_label_set_text(ui_Label6, "37");
    lv_label_set_text(ui_Label7, "52");
    lv_label_set_text(ui_Label1, "Пятница");
    lv_label_set_text(ui_Label2, "28 Ноября");
    lv_label_set_text(ui_Label3, "82%\n4.01V");
}

static void shot(const char *name, bool link, int sig)
{
    char path[128];
    signal_bars_set(ui_SignalBars, link, sig);
    snprintf(path, sizeof(path), "out/home_%s.ppm", name);
    render_snapshot(path);
}

static int check_counts(void)
{
    struct { bool link; int sig; int want; } t[] = {
        {true, 100, 4}, {true, 75, 3}, {true, 50, 2}, {true, 25, 1}, {true, 0, 0}, {true, -1, 0},
        {false, 100, 0}, {true, 62, 3}, {true, 1, 1}, {true, 101, 4},
    };
    int bad = 0;
    for (unsigned i = 0; i < sizeof(t) / sizeof(t[0]); i++) {
        int got = signal_bars_active_count(t[i].link, t[i].sig);
        if (got != t[i].want) { printf("FAIL active(%d,%d)=%d, ожидалось %d\n", t[i].link, t[i].sig, got, t[i].want); bad++; }
    }
    printf("signal_bars: %s\n", bad ? "ОШИБКИ" : "ceil(signal/25): OK");
    return bad;
}

int main(void)
{
    if (check_counts()) return 1;
    render_init();
    ui_ScreenHome_screen_init();
    lv_screen_load(ui_ScreenHome);
    fill_clock();
    shot("sig100", true, 100);
    shot("sig75", true, 75);
    shot("sig50", true, 50);
    shot("sig25", true, 25);
    shot("sig0", true, 0);
    shot("unknown", true, -1);
    shot("nolink", false, 75);
    shot("odd", true, 62);
    lv_obj_update_layout(ui_ScreenHome);
    int y = (int)lv_obj_get_y(ui_SignalBars);
    printf("signal_bars: y=%d (>=12), низ=%d, верх Label5=%d\n", y, y + SIGNAL_BARS_H, (int)lv_obj_get_y(ui_Label5));
    if (y < 12) { printf("FAIL: виджет в зоне скруглённых углов\n"); return 1; }
    return 0;
}
