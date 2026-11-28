#include "screen_calendar_logic.h"
#include "ui.h"
#include "month_grid.h"
#include "app_events.h"
#include "app_ui_lock.h"
#include "svc_store.h"
#include "esp_log.h"
#include <time.h>

static const char *TAG = "SCREEN_CALENDAR";

#define TIME_VALID_YEAR 2024      // раньше - RTC ещё не синхронизирован

static app_evt_sub_t s_sub_added, s_sub_removed;

// Бит (d-1) = в этот день месяца есть событие. Считается по кольцу событий из хранилища
// порциями (4 * 374 Б на стеке), без аллокаций.
static uint32_t compute_marks(int year, int month)
{
    uint32_t mask = 0;
    notify_data chunk[4];
    size_t first = 0, n;
    while ((n = store_ring_read(STORE_RING_EVENT, first, chunk, 4)) > 0) {
        for (size_t i = 0; i < n; i++) {
            time_t t = (time_t)chunk[i].ts;
            struct tm tm_ev;
            localtime_r(&t, &tm_ev);
            if (tm_ev.tm_year + 1900 == year && tm_ev.tm_mon + 1 == month) mask |= 1u << (tm_ev.tm_mday - 1);
        }
        first += n;
    }
    return mask;
}

static void refresh_marks(void)
{
    int y, m;
    month_grid_get_shown(ui_Calendar, &y, &m);
    month_grid_set_marks(ui_Calendar, compute_marks(y, m));
}

static void grid_changed_cb(lv_event_t *e)
{
    (void)e;
    refresh_marks();                       // пользователь перелистнул месяц
}

// esp_event-задача: LVGL только под мьютексом и с таймаутом (см. app_ui_lock.h)
static void store_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg; (void)base; (void)id; (void)data;
    if (!app_ui_lock(100)) return;
    if (ui_Calendar != NULL) refresh_marks();
    app_ui_unlock();
}

static void logic_init(void)
{
    time_t now = time(NULL);
    struct tm tm_now;
    localtime_r(&now, &tm_now);
    const bool synced = tm_now.tm_year + 1900 >= TIME_VALID_YEAR;

    month_grid_show(ui_Calendar, tm_now.tm_year + 1900, tm_now.tm_mon + 1);
    month_grid_set_today(ui_Calendar, tm_now.tm_year + 1900, tm_now.tm_mon + 1, synced ? tm_now.tm_mday : 0);
    lv_obj_add_event_cb(ui_Calendar, grid_changed_cb, LV_EVENT_VALUE_CHANGED, NULL);

    app_evt_subscribe(&s_sub_added, EVT_STORE_EVENT_ADDED, store_event_handler, NULL);
    app_evt_subscribe(&s_sub_removed, EVT_STORE_EVENT_REMOVED, store_event_handler, NULL);
    refresh_marks();

    ESP_LOGI(TAG, "Calendar screen logic initialized");
}

static void logic_deinit(void)
{
    app_evt_unsubscribe(&s_sub_added);
    app_evt_unsubscribe(&s_sub_removed);
}

lv_obj_t *screen_calendar_create(void)
{
    ui_ScreenCalendar_screen_init();
    logic_init();
    return ui_ScreenCalendar;
}

void screen_calendar_destroy(lv_obj_t *scr)
{
    (void)scr;
    logic_deinit();                        // подписки раньше, чем исчезнет экран
    ui_ScreenCalendar_screen_destroy();    // lv_obj_del (объект сам освободит свои данные) + обнуление ui_*
}
