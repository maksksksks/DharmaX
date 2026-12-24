// Сцена: настоящий экран «Система» (ui_ScreenSystem.c + screen_system_logic.c + system_format.c), ТЗ п. 3.4
#include <stdio.h>
#include <string.h>
#include "harness.h"
#include "ui.h"
#include "system_format.h"
#include "screen_system_logic.h"

void nav_replace_ex(const char *id, lv_screen_load_anim_t a, uint32_t t) { (void)id; (void)a; (void)t; }

// --- вместо system_info.c (ESP-IDF): фикстуры ---
static int g_mode;               // 0 - всё есть, 1 - нет SD/PSRAM/BLE/батареи/датчика, 2 - предельно длинные значения
static int g_collect_calls, g_sensor_on;
static int64_t g_uptime_us = 12345000000LL;
static int g_sec = 3;

void system_info_sensor_start(void) { g_sensor_on++; }
void system_info_sensor_stop(void) { g_sensor_on--; }
void system_info_collect(sys_info_t *i)
{
    g_collect_calls++;
    memset(i, 0, sizeof(*i));
    strcpy(i->chip_model, "ESP32-S3"); i->cores = 2; i->chip_rev = 2; i->cpu_mhz = 240;
    strcpy(i->fw_version, "1.4.2"); strcpy(i->fw_date, "Dec 19 2026"); strcpy(i->fw_time, "21:50:07");
    strcpy(i->idf, "v5.5.4"); i->reset_reason = g_mode == 2 ? 5 : 1; i->uptime_us = g_uptime_us;
    i->flash_bytes = 16u << 20; strcpy(i->flash_speed, "80m");
    i->heap_free = 182 * 1024; i->heap_min = 150 * 1024; i->heap_largest = 96 * 1024;
    i->cnt_notif = 3; i->cnt_events = 5; i->cnt_news = 12;
    i->brightness = 70; i->auto_brightness = true;
    i->bonds = 1; i->mac[0] = 0xAA; i->mac[1] = 0xBB; i->mac[2] = 0x0C; i->mac[3] = 0x0D; i->mac[4] = 0x0E; i->mac[5] = 0xFF;
    i->tm_local.tm_mday = 28; i->tm_local.tm_mon = 10; i->tm_local.tm_year = 125; i->tm_local.tm_hour = 14; i->tm_local.tm_min = 5; i->tm_local.tm_sec = g_sec;
    strcpy(i->tz_name, "MSK");
    if (g_mode != 1) {
        i->temp_valid = true; i->temp_c = 42.4f;
        i->psram_total = 8u << 20; i->psram_free = (uint32_t)(7.9 * 1048576);
        i->batt_valid = true; i->batt_pct = 82; i->batt_v = 4.01f;
        i->ble_connected = true; i->rssi_valid = true; i->rssi = -55; i->mtu = 247;
        i->sd_mounted = true; i->sd_total = (uint64_t)(14.8 * (1ULL << 30)); i->sd_free = (uint64_t)(12.1 * (1ULL << 30));
        i->time_synced = true;
    }
    if (g_mode == 2) { i->sd_total = 2ULL << 40; i->sd_free = 1ULL << 40; i->heap_free = 4000u * 1024 * 1024; i->bonds = 15; }
}

static int g_bad;
#define EXPECT(c, ...) do { if (!(c)) { g_bad++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static lv_obj_t *find_list(void)
{
    for (uint32_t i = 0; i < lv_obj_get_child_count(ui_ScreenSystem); i++) {
        lv_obj_t *o = lv_obj_get_child(ui_ScreenSystem, i);
        if (lv_obj_get_child_count(o) > 10) return o;
    }
    return NULL;
}

static void check_layout(lv_obj_t *list, const char *tag)
{
    lv_obj_update_layout(list);
    uint32_t n = lv_obj_get_child_count(list);
    EXPECT(n == 6 + 2 * SYS_ROW_COUNT, "[%s] меток %u, нужно %d", tag, (unsigned)n, 6 + 2 * SYS_ROW_COUNT);
    lv_area_t prev = {0}, a;
    for (uint32_t i = 0; i < n; i++) {
        lv_obj_get_coords(lv_obj_get_child(list, i), &a);
        EXPECT(a.x1 >= 12 && a.x2 <= 280 - 12 - 1, "[%s] метка %u выходит по X: %d..%d", tag, (unsigned)i, a.x1, a.x2);
        if (i > 0) EXPECT(a.y1 > prev.y2, "[%s] метка %u налезает на предыдущую (%d <= %d)", tag, (unsigned)i, a.y1, prev.y2);
        prev = a;
    }
}

int main(void)
{
    render_init();

    // ---------- Полный набор данных ----------
    g_mode = 0;
    lv_obj_t *scr = screen_system_create();
    lv_screen_load(scr);
    lv_obj_t *list = find_list();
    EXPECT(list != NULL, "список не найден");
    EXPECT(g_sensor_on == 1, "датчик не включён при открытии экрана");
    render_snapshot("out/system_top.ppm");
    check_layout(list, "полный");

    lv_obj_update_layout(list);
    int32_t room = lv_obj_get_scroll_bottom(list);
    EXPECT(room > 0, "список не прокручивается: scroll_bottom=%d", (int)room);
    EXPECT(lv_obj_get_scrollbar_mode(list) == LV_SCROLLBAR_MODE_OFF, "полосы прокрутки");
    printf("  список: %d меток, прокрутка %d px\n", (int)lv_obj_get_child_count(list), (int)room);

    lv_obj_scroll_to_y(list, room / 2, LV_ANIM_OFF);
    render_snapshot("out/system_mid.ppm");
    lv_obj_scroll_to_y(list, room, LV_ANIM_OFF);
    render_snapshot("out/system_bottom.ppm");
    lv_area_t last, la;
    lv_obj_get_coords(lv_obj_get_child(list, lv_obj_get_child_count(list) - 1), &last);
    lv_obj_get_coords(list, &la);
    EXPECT(last.y2 <= 456 - 16 + 1, "последняя строка не видна целиком: y2=%d", last.y2);
    lv_obj_scroll_to_y(list, 0, LV_ANIM_OFF);

    // ---------- Обновление раз в 2 с меняет только изменившееся ----------
    char before[SYS_ROW_COUNT][SYS_VAL_LEN];
    uint32_t base = lv_obj_get_child_count(list);
    (void)base;
    // значения лежат на нечётных позициях внутри секций; читаем через повторный сбор
    sys_info_t info; sys_view_t v0, v1;
    system_info_collect(&info); system_format(&info, &v0);
    memcpy(before, v0.val, sizeof(before));
    int calls0 = g_collect_calls;
    g_uptime_us += 2000000; g_sec += 2;
    render_advance_ms(2000);
    EXPECT(g_collect_calls == calls0 + 2 - 1 + 0 || g_collect_calls >= calls0 + 1, "таймер не вызвал сбор данных");
    system_info_collect(&info); system_format(&info, &v1);
    int changed = 0;
    for (int r = 0; r < SYS_ROW_COUNT; r++) if (strcmp(v0.val[r], v1.val[r]) != 0) changed++;
    EXPECT(changed == 2, "изменилось %d строк (ожидалось 2: время работы и время)", changed);
    // на экране ровно эти две строки обновились
    int shown_ok = 0;
    for (uint32_t i = 0; i < lv_obj_get_child_count(list); i++) {
        const char *t = lv_label_get_text(lv_obj_get_child(list, i));
        if (strcmp(t, v1.val[SYS_ROW_UPTIME]) == 0 || strcmp(t, v1.val[SYS_ROW_TIME]) == 0) shown_ok++;
    }
    EXPECT(shown_ok == 2, "на экране обновлены %d из 2 строк", shown_ok);

    // Удаление экрана: датчик выключен, таймер удалён (сбор данных прекращается).
    // Как в навигаторе: сначала загружается другой экран, потом старый удаляется.
    lv_obj_t *blank = lv_obj_create(NULL);
    lv_screen_load(blank);
    screen_system_destroy(scr);
    EXPECT(g_sensor_on == 0, "датчик не выключен при закрытии (счётчик %d)", g_sensor_on);
    int calls1 = g_collect_calls;
    render_advance_ms(6000);
    EXPECT(g_collect_calls == calls1, "таймер жив после destroy: %d вызовов", g_collect_calls - calls1);

    // ---------- Нет SD, PSRAM, BLE, батареи, датчика ----------
    g_mode = 1;
    scr = screen_system_create();
    lv_screen_load(scr);
    list = find_list();
    render_snapshot("out/system_minimal.ppm");
    check_layout(list, "минимальный");
    bool has_no_card = false, has_no_psram = false;
    for (uint32_t i = 0; i < lv_obj_get_child_count(list); i++) {
        const char *t = lv_label_get_text(lv_obj_get_child(list, i));
        if (strcmp(t, "нет карты") == 0) has_no_card = true;
        if (strcmp(t, "нет") == 0) has_no_psram = true;
    }
    EXPECT(has_no_card && has_no_psram, "нет текстов 'нет карты' / 'нет'");
    screen_system_destroy(scr);

    // ---------- Предельно длинные значения ----------
    g_mode = 2;
    scr = screen_system_create();
    lv_screen_load(scr);
    list = find_list();
    check_layout(list, "длинные");
    lv_obj_update_layout(list);
    lv_obj_scroll_to_y(list, lv_obj_get_scroll_bottom(list) / 3, LV_ANIM_OFF);
    render_snapshot("out/system_long.ppm");
    screen_system_destroy(scr);

    printf("scene_system: %s\n", g_bad ? "ОШИБКИ" : "OK");
    return g_bad ? 1 : 0;
}
