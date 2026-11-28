#include "store_feed.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "app_events.h"
#include "app_ui_lock.h"
#include "esp_log.h"

static const char *TAG = "STORE_FEED";

#define REPLAY_CHUNK     4      // 4 * 374 Б на стеке вместо 50 * 374 Б
#define UI_LOCK_MS       100    // таймаут, НЕ -1: см. app_ui_lock.h

struct store_feed_s {
    card_feed_t feed;
    store_ring_t ring;
    app_evt_sub_t sub_add;
    app_evt_sub_t sub_del;
};

static const struct {
    int32_t evt_add;
    int32_t evt_del;
    bool hide_title_if_app;      // уведомления: заголовок = имя приложения -> не дублируем
} KIND[] = {
    [STORE_RING_NOTIFY] = { EVT_STORE_NOTIFICATION_ADDED, EVT_STORE_NOTIFICATION_REMOVED, true  },
    [STORE_RING_EVENT]  = { EVT_STORE_EVENT_ADDED,        EVT_STORE_EVENT_REMOVED,        false },
    [STORE_RING_NEWS]   = { EVT_STORE_NEWS_ADDED,         EVT_STORE_NEWS_REMOVED,         false },
};

static void to_card(const store_feed_t f, const notify_data *n, card_feed_item_t *out, char *time_buf, size_t sz)
{
    time_t raw = (time_t)n->ts;
    struct tm tm_info;
    localtime_r(&raw, &tm_info);
    strftime(time_buf, sz, "%H:%M", &tm_info);

    out->id = n->id;
    out->grp = n->grp;
    out->header_left = n->app;
    out->header_right = time_buf;
    out->title = (KIND[f->ring].hide_title_if_app && (!n->title[0] || strcmp(n->app, n->title) == 0)) ? "" : n->title;
    out->body = n->txt;
}

static void add_card(store_feed_t f, const notify_data *n, bool quiet)
{
    card_feed_item_t item;
    char time_buf[6];
    to_card(f, n, &item, time_buf, sizeof(time_buf));
    if (n->id[0]) card_feed_remove_by_id(f->feed, n->id);   // обновление существующего
    if (quiet) card_feed_add_quiet(f->feed, &item);
    else card_feed_add(f->feed, &item);
}

// Контекст esp_event-задачи, поэтому LVGL - только под мьютексом и с таймаутом.
static void on_store_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)base;
    store_feed_t f = (store_feed_t)arg;
    if (!app_ui_lock(UI_LOCK_MS)) {
        ESP_LOGW(TAG, "UI busy, live update dropped (will show on next open)");
        return;
    }
    if (id == KIND[f->ring].evt_add) {
        add_card(f, (const notify_data *)data, false);
    } else if (id == KIND[f->ring].evt_del) {
        const notify_del_data *d = (const notify_del_data *)data;
        if (d->grp[0]) card_feed_remove_by_group(f->feed, d->grp);
        else card_feed_remove_by_id(f->feed, d->id);
    }
    app_ui_unlock();
}

static void on_swiped(const char *id, void *ctx)
{
    // Вызывается из LVGL-задачи. Хранилище забывает запись, иначе она вернулась бы при следующем create().
    store_ring_del((store_ring_t)(uintptr_t)ctx, id, "");
}

store_feed_t store_feed_create(lv_obj_t *parent, store_ring_t ring)
{
    store_feed_t f = calloc(1, sizeof(*f));
    if (!f) return NULL;
    f->ring = ring;
    f->feed = card_feed_create(parent, 0);          // 0 = без таймеров автоудаления
    if (!f->feed) { free(f); return NULL; }

    lv_obj_t *container = card_feed_get_container(f->feed);
    lv_obj_set_size(container, lv_pct(100), lv_pct(78));
    lv_obj_set_align(container, LV_ALIGN_BOTTOM_MID);
    card_feed_set_on_remove(f->feed, on_swiped, (void *)(uintptr_t)ring);

    app_evt_subscribe(&f->sub_add, KIND[ring].evt_add, on_store_event, f);
    app_evt_subscribe(&f->sub_del, KIND[ring].evt_del, on_store_event, f);

    notify_data chunk[REPLAY_CHUNK];
    size_t first = 0, n;
    while ((n = store_ring_read(ring, first, chunk, REPLAY_CHUNK)) > 0) {
        for (size_t i = 0; i < n; i++) add_card(f, &chunk[i], true);
        first += n;
    }
    card_feed_scroll_to_end(f->feed);
    ESP_LOGI(TAG, "feed %d: %u cards restored", (int)ring, (unsigned)first);
    return f;
}

void store_feed_destroy(store_feed_t f)
{
    if (!f) return;
    app_evt_unsubscribe(&f->sub_add);
    app_evt_unsubscribe(&f->sub_del);
    card_feed_destroy(f->feed);
    free(f);
}
