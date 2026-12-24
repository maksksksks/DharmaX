// Сцена: настоящий оверлей выбора режима USB (ui_usb_menu.c), ТЗ п. 5.2
#include <stdio.h>
#include <string.h>
#include "harness.h"
#include "ui.h"
#include "app_events.h"
#include "app_ui_lock.h"
#include "sd_card_bsp.h"
#include "svc_usb.h"
#include "ui_usb_menu.h"

// --- заглушки окружения ---
static bool g_locked;
static int g_probe_calls, g_probe_locked, g_wake_unlocked;
bool app_ui_lock(int ms) { (void)ms; g_locked = true; return true; }
void app_ui_unlock(void) { g_locked = false; }
static int g_wake;
void svc_screen_sleep_wake_up(void) { g_wake++; if (!g_locked) g_wake_unlocked++; }   // в проде это nav_pop(): только под блокировкой LVGL
esp_err_t sd_card_probe(sd_card_info_t *o) { g_probe_calls++; if (g_locked) g_probe_locked++; (void)o; return 0; }
static esp_event_handler_t g_plug_cb;
esp_err_t app_evt_subscribe(app_evt_sub_t *s, int32_t id, esp_event_handler_t cb, void *arg)
{ (void)arg; s->id = id; s->inst = (void *)1; if (id == EVT_USB_PLUGGED || id == EVT_USB_UNPLUGGED) g_plug_cb = cb; return ESP_OK; }
void app_evt_unsubscribe(app_evt_sub_t *s) { s->inst = NULL; }

// --- заглушка svc_usb: что реализовано и наличие карты задаёт сцена ---
static bool g_card = true, g_disk_impl = false, g_charge_impl = false;
static int g_selected = -1, g_select_calls;
bool svc_usb_mode_implemented(svc_usb_mode_t m) { return m == SVC_USB_MODE_COM || (m == SVC_USB_MODE_DISK && g_disk_impl) || (m == SVC_USB_MODE_CHARGE && g_charge_impl); }
const char *svc_usb_mode_blocked_reason(svc_usb_mode_t m)
{
    if (m == SVC_USB_MODE_DISK) { if (!g_card) return "нет карты"; if (!g_disk_impl) return "не включено"; return NULL; }
    if (m == SVC_USB_MODE_CHARGE && !g_charge_impl) return "не включено";
    return NULL;
}
esp_err_t svc_usb_select_mode(svc_usb_mode_t m) { g_selected = (int)m; g_select_calls++; return ESP_OK; }

static int g_bad;
#define EXPECT(c, ...) do { if (!(c)) { g_bad++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static lv_obj_t *bg(void) { return lv_obj_get_child(lv_layer_top(), 0); }

// Дочерние кнопки оверлея
static int buttons(lv_obj_t *o, lv_obj_t **out, int max)
{
    int n = 0;
    for (uint32_t i = 0; i < lv_obj_get_child_count(o) && n < max; i++) {
        lv_obj_t *c = lv_obj_get_child(o, i);
        if (lv_obj_check_type(c, &lv_button_class)) out[n++] = c;
    }
    return n;
}

static void check_layout(const char *tag, int expect_main)
{
    lv_obj_t *b[8];
    int n = buttons(bg(), b, 8);
    EXPECT(n == expect_main + 1, "[%s] кнопок %d, нужно %d (+ «✕»)", tag, n, expect_main + 1);
    lv_area_t a[8];
    for (int i = 0; i < n; i++) { lv_obj_update_layout(b[i]); lv_obj_get_coords(b[i], &a[i]); }
    lv_area_t title; lv_obj_get_coords(lv_obj_get_child(bg(), 0), &title);
    for (int i = 0; i < n; i++) {
        printf("  [%s] кнопка %d: x=%d..%d y=%d..%d (%dx%d)\n", tag, i, a[i].x1, a[i].x2, a[i].y1, a[i].y2, lv_area_get_width(&a[i]), lv_area_get_height(&a[i]));
        EXPECT(a[i].x1 >= 0 && a[i].x2 < 280 && a[i].y1 >= 0 && a[i].y2 < 456, "[%s] кнопка %d вне экрана", tag, i);
        for (int j = i + 1; j < n; j++) {
            bool ox = a[i].x1 <= a[j].x2 && a[j].x1 <= a[i].x2, oy = a[i].y1 <= a[j].y2 && a[j].y1 <= a[i].y2;
            EXPECT(!(ox && oy), "[%s] кнопки %d и %d пересекаются", tag, i, j);
        }
    }
    // Крестик 56 x 56 справа вверху и не пересекается с заголовком
    lv_obj_t *close = NULL;
    for (int i = 0; i < n; i++) if (lv_area_get_width(&a[i]) == 56) close = b[i];
    EXPECT(close != NULL, "[%s] нет «✕» 56x56", tag);
    if (close) {
        lv_area_t c; lv_obj_get_coords(close, &c);
        EXPECT(!(title.x1 <= c.x2 && c.x1 <= title.x2 && title.y1 <= c.y2 && c.y1 <= title.y2), "[%s] «✕» пересекает заголовок", tag);
        EXPECT(c.x2 <= 279 - 8 + 1 && c.y1 >= 8, "[%s] «✕» не в углу с отступом", tag);
    }
    // Основные кнопки: ширина 248, зазор 14
    int mains = 0; lv_area_t prev = {0};
    for (int i = 0; i < n; i++) {
        if (lv_area_get_width(&a[i]) != 248) continue;
        if (mains > 0) EXPECT(a[i].y1 - prev.y2 - 1 == 14, "[%s] зазор %d, нужно 14", tag, a[i].y1 - prev.y2 - 1);
        prev = a[i]; mains++;
    }
    EXPECT(mains == expect_main, "[%s] основных кнопок %d", tag, mains);
}

int main(void)
{
    render_init();
    lv_obj_t *scr = lv_obj_create(NULL);              // «текущий экран» под оверлеем
    lv_screen_load(scr);
    ui_usb_menu_init();
    EXPECT(g_plug_cb != NULL, "нет подписки на USB-события");

    // ---- 1. Прошивка как сейчас: «COM» + неактивный «USB-диск», «Только зарядка» скрыта ----
    g_card = true; g_disk_impl = false; g_charge_impl = false;
    g_plug_cb(NULL, NULL, EVT_USB_PLUGGED, NULL);
    EXPECT(g_wake == 1, "экран не разбужен перед показом меню");
    EXPECT(g_wake_unlocked == 0, "экран разбужен БЕЗ блокировки LVGL (выход из AOD - это nav_pop)");
    EXPECT(g_probe_calls == 1 && g_probe_locked == 0, "карта не проверена до блокировки (вызовов %d, под блокировкой %d)", g_probe_calls, g_probe_locked);
    render_snapshot("out/usb_now.ppm");
    EXPECT(ui_usb_menu_is_open(), "меню не открылось по EVT_USB_PLUGGED");
    check_layout("2 кнопки", 2);
    {
        lv_obj_t *b[8]; int n = buttons(bg(), b, 8);
        int clickable = 0;
        for (int i = 0; i < n; i++) if (lv_obj_has_flag(b[i], LV_OBJ_FLAG_CLICKABLE)) clickable++;
        EXPECT(clickable == 2, "кликабельных кнопок %d (COM и «✕»)", clickable);
        // Нажатие на неактивный «USB-диск» ничего не делает
        for (int i = 0; i < n; i++) if (!lv_obj_has_flag(b[i], LV_OBJ_FLAG_CLICKABLE)) lv_obj_send_event(b[i], LV_EVENT_CLICKED, NULL);
        EXPECT(g_select_calls == 0 && ui_usb_menu_is_open(), "неактивная кнопка сработала");
    }
    // Повторный EVT_USB_PLUGGED не плодит второе меню
    g_plug_cb(NULL, NULL, EVT_USB_PLUGGED, NULL);
    EXPECT(lv_obj_get_child_count(lv_layer_top()) == 1, "на слое %d оверлеев", (int)lv_obj_get_child_count(lv_layer_top()));

    // Выбор COM кнопкой закрывает меню
    {
        lv_obj_t *b[8]; buttons(bg(), b, 8);
        lv_obj_send_event(b[1], LV_EVENT_CLICKED, NULL);     // b[0] - «✕» или COM, в обоих случаях режим COM
        EXPECT(g_selected == SVC_USB_MODE_COM && !ui_usb_menu_is_open(), "COM не выбран/не закрыт (%d)", g_selected);
        EXPECT(lv_obj_get_child_count(lv_layer_top()) == 0, "оверлей остался на слое");
    }

    // ---- 2. Нет карты: подпись и неактивность ----
    g_card = false; g_select_calls = 0;
    g_plug_cb(NULL, NULL, EVT_USB_PLUGGED, NULL);
    render_snapshot("out/usb_nocard.ppm");
    {
        int found = 0;
        lv_obj_t *b[8]; int n = buttons(bg(), b, 8);
        for (int i = 0; i < n; i++)
            for (uint32_t k = 0; k < lv_obj_get_child_count(b[i]); k++)
                if (strcmp(lv_label_get_text(lv_obj_get_child(b[i], k)), "нет карты") == 0) found++;
        EXPECT(found == 1, "подпись «нет карты» найдена %d раз", found);
    }
    // Отключение кабеля убирает меню
    g_plug_cb(NULL, NULL, EVT_USB_UNPLUGGED, NULL);
    EXPECT(!ui_usb_menu_is_open(), "меню не убрано по EVT_USB_UNPLUGGED");

    // ---- 3. Автозакрытие 15 с и сброс таймера касанием ----
    g_card = true; g_select_calls = 0; g_selected = -1;
    ui_usb_menu_show();
    render_advance_ms(14900);
    EXPECT(ui_usb_menu_is_open(), "закрылось раньше 15 с");
    render_advance_ms(200);
    EXPECT(!ui_usb_menu_is_open() && g_selected == SVC_USB_MODE_COM, "не закрылось через 15 с с выбором COM (selected=%d)", g_selected);

    g_selected = -1;
    render_indev_init();
    ui_usb_menu_show();
    render_advance_ms(10000);
    render_touch(140, 420, true);  render_advance_ms(60);            // касание пустого места меню
    render_touch(140, 420, false); render_advance_ms(60);
    render_advance_ms(10000);
    EXPECT(ui_usb_menu_is_open(), "касание не сбросило таймер бездействия");
    render_advance_ms(6000);
    EXPECT(!ui_usb_menu_is_open() && g_selected == SVC_USB_MODE_COM, "после 15 с без касаний меню не закрылось");

    // ---- 4. Все три режима реализованы: три кнопки 248 x 96 ----
    g_disk_impl = true; g_charge_impl = true; g_card = true;
    ui_usb_menu_show();
    render_snapshot("out/usb_three.ppm");
    check_layout("3 кнопки", 3);
    {
        lv_obj_t *b[8]; int n = buttons(bg(), b, 8);
        int tall96 = 0;
        for (int i = 0; i < n; i++) { lv_area_t a; lv_obj_get_coords(b[i], &a); if (lv_area_get_width(&a) == 248 && lv_area_get_height(&a) == 96) tall96++; }
        EXPECT(tall96 == 3, "кнопок 248x96: %d", tall96);
        // «Только зарядка» выбирается
        g_selected = -1;
        for (int i = 0; i < n; i++) {
            lv_obj_t *lbl = lv_obj_get_child(b[i], 0);
            if (strcmp(lv_label_get_text(lbl), "Только зарядка") == 0) lv_obj_send_event(b[i], LV_EVENT_CLICKED, NULL);
        }
        EXPECT(g_selected == SVC_USB_MODE_CHARGE, "«Только зарядка» не выбрана");
    }

    printf("scene_usb: %s\n", g_bad ? "ОШИБКИ" : "OK");
    return g_bad ? 1 : 0;
}
