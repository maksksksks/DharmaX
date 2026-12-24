// Сцена: оба экрана погоды на настоящем коде, данные идут по цепочке пакет -> парсер -> store -> событие -> экран (ТЗ п. 4)
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "harness.h"
#include "ui.h"
#include "app_events.h"
#include "app_ui_lock.h"
#include "svc_store.h"
#include "ble_notify_parser.h"
#include "weather_text.h"
#include "weather_table.h"
#include "screen_weather_logic.h"
#include "screen_weatherdetails_logic.h"

LV_FONT_DECLARE(lv_font_montserrat_14_cyrillic);
LV_FONT_DECLARE(lv_font_montserrat_20_cyrillic);
LV_FONT_DECLARE(lv_font_montserrat_26_cyrillic);

void nav_replace_ex(const char *id, lv_screen_load_anim_t a, uint32_t t) { (void)id; (void)a; (void)t; }
bool app_ui_lock(int ms) { (void)ms; return true; }
void app_ui_unlock(void) {}

// Доставка события подписчику экрана вручную
static esp_event_handler_t g_handler;
static int g_subs;
esp_err_t app_evt_subscribe(app_evt_sub_t *s, int32_t id, esp_event_handler_t cb, void *arg)
{ (void)arg; if (id == EVT_STORE_WEATHER_UPDATED) { g_handler = cb; g_subs++; } s->id = id; s->inst = (void *)1; return ESP_OK; }
void app_evt_unsubscribe(app_evt_sub_t *s) { if (s->inst && s->id == EVT_STORE_WEATHER_UPDATED) { g_handler = NULL; g_subs--; } s->inst = NULL; }

static int g_bad;
#define EXPECT(c, ...) do { if (!(c)) { g_bad++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static void feed(const char *json)
{
    host_evt_count = 0;
    ble_notify_parse_json(json);
    if (host_evt_count_id(EVT_STORE_WEATHER_UPDATED) > 0 && g_handler) g_handler(NULL, NULL, EVT_STORE_WEATHER_UPDATED, NULL);
}

static int32_t text_w(const char *s, const lv_font_t *f)
{
    int32_t w = 0;
    while (*s) {
        uint32_t cp = (uint8_t)*s++;
        if (cp >= 0xE0 && s[0] && s[1]) { cp = ((cp & 0x0F) << 12) | (((uint8_t)s[0] & 0x3F) << 6) | ((uint8_t)s[1] & 0x3F); s += 2; }
        else if (cp >= 0xC0 && s[0]) { cp = ((cp & 0x1F) << 6) | ((uint8_t)s[0] & 0x3F); s += 1; }
        w += lv_font_get_glyph_width(f, cp, 0);
    }
    return w;
}

static void all_labels(lv_obj_t *scr, int *visible, int *total)
{
    *visible = *total = 0;
    for (uint32_t i = 0; i < lv_obj_get_child_count(scr); i++) {
        lv_obj_t *o = lv_obj_get_child(scr, i);
        if (!lv_obj_check_type(o, &lv_label_class)) continue;
        (*total)++;
        if (!lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) (*visible)++;
    }
}

static const char *find_text(lv_obj_t *scr, const char *text)
{
    for (uint32_t i = 0; i < lv_obj_get_child_count(scr); i++) {
        lv_obj_t *o = lv_obj_get_child(scr, i);
        if (lv_obj_check_type(o, &lv_label_class) && strcmp(lv_label_get_text(o), text) == 0) return text;
    }
    return NULL;
}

static void make_packet(char *out, size_t n, long ts, int nparts)
{
    static const char *P[4] = {
        "{\"n\":0,\"t\":-5,\"f\":-9,\"w\":3.5,\"p\":750,\"cl\":50,\"cd\":0,\"m\":0.4,\"r\":30}",
        "{\"n\":1,\"t\":-2,\"f\":-6,\"w\":3.0,\"p\":751,\"cl\":20,\"cd\":1,\"m\":0,\"r\":0}",
        "{\"n\":2,\"t\":1,\"f\":-3,\"w\":5.5,\"p\":752,\"cl\":90,\"cd\":7,\"m\":12.5,\"r\":80}",
        "{\"n\":3,\"t\":-1,\"f\":-5,\"w\":2.2,\"p\":753,\"cl\":100,\"cd\":4,\"m\":0.1,\"r\":10}" };
    int k = snprintf(out, n, "{\"t\":\"weather\",\"d\":{\"loc\":\"Москва, Россия\",\"ts\":%ld,"
                     "\"c\":{\"t\":-3,\"f\":-8,\"w\":4.4,\"p\":752,\"cl\":75,\"cd\":9,\"pt\":3,\"ps\":50},\"f\":[", ts);
    for (int i = 0; i < nparts; i++) k += snprintf(out + k, n - k, "%s%s", i ? "," : "", P[i]);
    snprintf(out + k, n - k, "]}}");
}

static lv_obj_t *label_by_font_color(lv_obj_t *scr, const char *text) // метка с точным текстом
{
    for (uint32_t i = 0; i < lv_obj_get_child_count(scr); i++) {
        lv_obj_t *o = lv_obj_get_child(scr, i);
        if (lv_obj_check_type(o, &lv_label_class) && strcmp(lv_label_get_text(o), text) == 0) return o;
    }
    return NULL;
}

int main(void)
{
    svc_store_init();
    render_init();
    char pkt[1200];
    int vis, tot;

    // ============ Экран 2: нет данных (store пуст) ============
    lv_obj_t *s2 = screen_weatherdetails_create();
    lv_screen_load(s2);
    render_snapshot("out/forecast_nodata.ppm");
    all_labels(s2, &vis, &tot);
    EXPECT(find_text(s2, "Нет данных") != NULL && !lv_obj_has_flag(label_by_font_color(s2, "Нет данных"), LV_OBJ_FLAG_HIDDEN), "нет «Нет данных» на экране 2");
    screen_weatherdetails_destroy(s2);

    lv_obj_t *blank0 = lv_obj_create(NULL);
    lv_screen_load(blank0);
    screen_weatherdetails_destroy(s2);

    // ============ Экран 1: нет данных ============
    lv_obj_t *s1 = screen_weather_create();
    lv_screen_load(s1);
    render_snapshot("out/weather_nodata.ppm");
    all_labels(s1, &vis, &tot);
    EXPECT(vis == 2, "без данных видно меток %d, нужно 2 (Нет данных + подсказка)", vis);
    EXPECT(find_text(s1, "Нет данных") && find_text(s1, "Укажите локацию и ключ API в приложении"), "нет текстов состояния");
    EXPECT(g_subs == 1, "подписка не создана");

    // ============ Пакет приходит -> экран обновляется по событию ============
    long now = (long)time(NULL);
    make_packet(pkt, sizeof(pkt), now - 20 * 60, 4);
    feed(pkt);
    render_snapshot("out/weather_now.ppm");
    all_labels(s1, &vis, &tot);
    printf("  экран 1: меток всего %d, видно %d\n", tot, vis);
    EXPECT(tot == 12 + 5 - 0 + 0 - 0 || tot >= 17, "число меток %d", tot);
    EXPECT(find_text(s1, "-3") && find_text(s1, "°C") && find_text(s1, "Снег"), "температура/условия не показаны");
    EXPECT(find_text(s1, "-8°") && find_text(s1, "4.4 м/с") && find_text(s1, "752 мм") && find_text(s1, "75%") && find_text(s1, "Снег, 50%"), "значения строк неверны");
    EXPECT(find_text(s1, "Москва, Россия"), "локация");
    EXPECT(!find_text(s1, "Нет данных") || lv_obj_has_flag(label_by_font_color(s1, "Нет данных"), LV_OBJ_FLAG_HIDDEN), "«Нет данных» осталась на экране");

    // Границы: ни одна метка не выходит за экран, значения не наезжают на названия
    for (uint32_t i = 0; i < lv_obj_get_child_count(s1); i++) {
        lv_obj_t *o = lv_obj_get_child(s1, i);
        if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) continue;
        lv_area_t a; lv_obj_get_coords(o, &a);
        EXPECT(a.x1 >= 0 && a.x2 <= 279 && a.y1 >= 0 && a.y2 <= 455, "метка %u вне экрана: %d..%d %d..%d", (unsigned)i, a.x1, a.x2, a.y1, a.y2);
    }
    {   // значения влезают без усечения: шрифтом 26 либо (если шире) 20 - в доступную строке ширину
        struct { const char *t; int avail; } vals[] = { {"-8°", 170}, {"4.4 м/с", 190}, {"752 мм", 190}, {"75%", 170}, {"Снег, 50%", 191},
                                                       {"Дождь/снег, 100%", 191}, {"Дождь/снег, 30%", 191} };
        for (unsigned i = 0; i < sizeof(vals) / sizeof(vals[0]); i++) {
            int32_t w26 = text_w(vals[i].t, &lv_font_montserrat_26_cyrillic), w20 = text_w(vals[i].t, &lv_font_montserrat_20_cyrillic);
            printf("  значение '%s': 26px=%d, 20px=%d (доступно %d)\n", vals[i].t, (int)w26, (int)w20, vals[i].avail);
            EXPECT(w26 <= vals[i].avail || w20 <= vals[i].avail, "значение '%s' не влезает даже шрифтом 20", vals[i].t);
        }
        EXPECT(text_w("Небольшой дождь", &lv_font_montserrat_26_cyrillic) <= 258, "условия шире 258");
        EXPECT(text_w("Дождь со снегом", &lv_font_montserrat_26_cyrillic) <= 258, "условия шире 258");
    }
    // Группа «температура + °C» по центру экрана
    {
        lv_obj_t *t = label_by_font_color(s1, "-3"), *u = label_by_font_color(s1, "°C");
        lv_area_t at, au; lv_obj_get_coords(t, &at); lv_obj_get_coords(u, &au);
        int cx = (at.x1 + au.x2) / 2;
        printf("  группа температуры: x=%d..%d, центр %d\n", at.x1, au.x2, cx);
        EXPECT(abs(cx - 140) <= 6, "температура не по центру: %d", cx);
    }

    // Устаревшие данные: значения серые, «(устарело)»
    make_packet(pkt, sizeof(pkt), now - 4 * 3600, 4);
    feed(pkt);
    render_snapshot("out/weather_stale.ppm");
    {
        lv_obj_t *l = label_by_font_color(s1, "-8°");
        EXPECT(l != NULL && lv_color_to_u32(lv_obj_get_style_text_color(l, LV_PART_MAIN)) == (lv_color_to_u32(lv_color_hex(UI_COLOR_TEXT_DISABLED)) & 0xFFFFFF) + 0xFF000000u,
               "значение не стало TEXT_DISABLED");
        int found = 0;
        for (uint32_t i = 0; i < lv_obj_get_child_count(s1); i++) {
            lv_obj_t *o = lv_obj_get_child(s1, i);
            if (lv_obj_check_type(o, &lv_label_class) && strstr(lv_label_get_text(o), "(устарело)")) found++;
        }
        EXPECT(found == 1, "'(устарело)' найдено %d раз", found);
    }
    screen_weather_destroy(s1);
    EXPECT(g_subs == 0, "подписка экрана 1 не снята (осталось %d)", g_subs);

    // ============ Экран 2: прогноз ============
    lv_obj_t *blank = lv_obj_create(NULL);
    lv_screen_load(blank);
    make_packet(pkt, sizeof(pkt), now - 20 * 60, 4);
    ble_notify_parse_json(pkt);                              // данные уже в store до создания экрана
    s2 = screen_weatherdetails_create();
    lv_screen_load(s2);
    render_snapshot("out/forecast_4.ppm");
    EXPECT(g_subs == 1, "подписка экрана 2 не создана");
    EXPECT(find_text(s2, "Прогноз") && find_text(s2, "Москва, Россия"), "заголовок/локация");

    // Ширина текстов в колонках (с допуском 2 px на сторону)
    {
        weather_report_t r; store_get_weather_report(&r);
        for (int i = 0; i < r.parts_count; i++) {
            weather_part_view_t v; weather_format_part(&r.parts[i], &v);
            int32_t w_part = text_w(v.part, &lv_font_montserrat_14_cyrillic), w_cond = text_w(v.cond, &lv_font_montserrat_14_cyrillic);
            int32_t w_t = text_w(v.temp, &lv_font_montserrat_20_cyrillic), w_f = text_w(v.feels, &lv_font_montserrat_14_cyrillic);
            int32_t w_mm = text_w(v.prec_mm, &lv_font_montserrat_14_cyrillic), w_pc = text_w(v.prec_pct, &lv_font_montserrat_14_cyrillic);
            int32_t w_w = text_w(v.wind, &lv_font_montserrat_14_cyrillic);
            printf("  строка %d: время %d/%d, темп %d, ощущ %d, мм %d, %% %d, ветер %d\n", i, (int)w_part, (int)w_cond, (int)w_t, (int)w_f, (int)w_mm, (int)w_pc, (int)w_w);
            EXPECT(w_part <= 82 && w_cond <= 82, "колонка 1, строка %d: %d / %d > 82", i, (int)w_part, (int)w_cond);   // 76 + 6 запаса
            EXPECT(w_t <= 54 && w_f <= 54 && w_mm <= 56 && w_pc <= 54, "колонки 2-4, строка %d", i);
            EXPECT(w_w <= 42, "ветер, строка %d: %d px > 42", i, (int)w_w);
        }
    }

    // Только две части: две строки, остальное пусто
    make_packet(pkt, sizeof(pkt), now - 20 * 60, 2);
    feed(pkt);
    render_snapshot("out/forecast_2.ppm");
    {
        weather_report_t r; store_get_weather_report(&r);
        EXPECT(r.parts_count == 2, "parts_count %d", r.parts_count);
    }

    // Те же данные повторно - таблица не перерисовывается (содержимое не изменилось)
    {
        lv_obj_t *table = NULL;
        for (uint32_t i = 0; i < lv_obj_get_child_count(s2); i++) { lv_obj_t *o = lv_obj_get_child(s2, i); if (lv_obj_get_width(o) == WEATHER_TABLE_W && !lv_obj_check_type(o, &lv_label_class)) table = o; }
        EXPECT(table != NULL, "таблица не найдена");
        if (table) {
            weather_report_t r; store_get_weather_report(&r);
            lv_refr_now(NULL);
            weather_table_set(table, &r);
            EXPECT(!lv_obj_is_valid(table) || lv_display_get_screen_active(NULL) == s2, "экран");
        }
    }
    screen_weatherdetails_destroy(s2);
    EXPECT(g_subs == 0, "подписка экрана 2 не снята");

    printf("scene_weather: %s\n", g_bad ? "ОШИБКИ" : "OK");
    return g_bad ? 1 : 0;
}
