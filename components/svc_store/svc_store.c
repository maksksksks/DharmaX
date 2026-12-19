#include "svc_store.h"

#include <math.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"

static const char *TAG = "SVC_STORE";

#define LOCK_TIMEOUT_MS   500
#define POST_TIMEOUT_MS   20      // не блокируем BLE-хост надолго: данные уже в хранилище
#define TIME_VALID_YEAR   124     // tm_year: 2024+, до этого RTC считается несинхронизированным

// ---------------------------------------------------------------------------
// Кольцо записей notify_data. Логический индекс 0 - самая старая запись.
// ---------------------------------------------------------------------------
typedef struct {
    notify_data *items;
    uint16_t cap;
    uint16_t head;     // физический индекс самой старой записи
    uint16_t count;
} ring_t;

static notify_data s_notif_buf[STORE_NOTIFY_CAP];
static notify_data s_event_buf[STORE_EVENT_CAP];
static notify_data s_news_buf[STORE_NEWS_CAP];

static ring_t s_notif = { s_notif_buf, STORE_NOTIFY_CAP, 0, 0 };
static ring_t s_event = { s_event_buf, STORE_EVENT_CAP,  0, 0 };
static ring_t s_news  = { s_news_buf,  STORE_NEWS_CAP,   0, 0 };

static notify_data *ring_at(ring_t *r, size_t i)
{
    return &r->items[(r->head + i) % r->cap];
}

static void ring_push(ring_t *r, const notify_data *n)
{
    if (r->count == r->cap) {                    // полное: затираем самую старую
        r->items[r->head] = *n;
        r->head = (r->head + 1) % r->cap;
    } else {
        *ring_at(r, r->count) = *n;
        r->count++;
    }
}

// Удаляет все записи, подходящие под (id | grp). Один проход со сжатием.
// grp непустой -> по группе; иначе по id. Возвращает число удалённых.
static size_t ring_remove(ring_t *r, const char *id, const char *grp)
{
    const bool by_grp = (grp != NULL && grp[0] != '\0');
    if (!by_grp && (id == NULL || id[0] == '\0')) return 0;

    size_t w = 0;
    for (size_t i = 0; i < r->count; i++) {
        const notify_data *it = ring_at(r, i);
        const bool match = by_grp ? (strcmp(it->grp, grp) == 0) : (strcmp(it->id, id) == 0);
        if (match) continue;
        if (w != i) *ring_at(r, w) = *it;
        w++;
    }
    size_t removed = r->count - w;
    r->count = (uint16_t)w;
    return removed;
}

static size_t ring_copy_out(ring_t *r, notify_data *out, size_t max_count)
{
    if (out == NULL || max_count == 0) return 0;
    size_t n = r->count < max_count ? r->count : max_count;
    size_t skip = r->count - n;                  // при нехватке места берём самые новые
    for (size_t i = 0; i < n; i++) out[i] = *ring_at(r, skip + i);
    return n;
}

// ---------------------------------------------------------------------------
// Снимки
// ---------------------------------------------------------------------------
static struct {
    uint32_t total;                           // шаги за сегодня (то, что видит UI)
    float intensity;
    bool valid;
    int day;                                  // tm_yday, -1 = ещё не знаем
    int64_t offset;                           // total = offset + raw (копит шаги до перезапуска датчика)
    int64_t last_raw;                         // последнее сырое значение датчика, -1 = после загрузки неизвестно
    uint16_t buckets[STORE_STEP_BUCKETS];
    // --- сохранение в NVS ---
    uint32_t saved_total;
    int64_t  saved_at;                        // секунды Unix, 0 = ещё не сохраняли с момента загрузки
} s_steps = { .day = -1, .last_raw = -1 };

static battery_data_t s_bat, s_bat_pub;       // s_bat_pub - последнее ОПУБЛИКОВАННОЕ
static bool s_bat_valid, s_bat_pub_valid;

static weather_report_t s_weather;
static bool s_weather_valid;

static int8_t s_rssi = STORE_RSSI_NONE, s_rssi_pub = STORE_RSSI_NONE;

static bool s_link;

static timer_state_t s_timer;
static stopwatch_state_t s_sw;

static media_data_t s_media;
static bool s_media_valid;

static phone_status_data_t s_phone;
static bool s_phone_valid;

// ---------------------------------------------------------------------------
// Инфраструктура
// ---------------------------------------------------------------------------
static StaticSemaphore_t s_mtx_storage;
static SemaphoreHandle_t s_mtx = NULL;
static time_t (*s_now)(void) = NULL;

static bool lock(void)
{
    if (s_mtx == NULL) {
        ESP_LOGE(TAG, "svc_store_init() не вызван");
        return false;
    }
    return xSemaphoreTake(s_mtx, pdMS_TO_TICKS(LOCK_TIMEOUT_MS)) == pdTRUE;
}

static void unlock(void)
{
    xSemaphoreGive(s_mtx);
}

static void publish(int32_t evt, const void *data, size_t size)
{
    // Вызывать только ПОСЛЕ unlock(): подписчик может сразу прочитать хранилище.
    // esp_event копирует data, поэтому передавать указатель на локальную копию безопасно.
    esp_err_t err = esp_event_post(APP_EVENTS, evt, (void *)data, size, pdMS_TO_TICKS(POST_TIMEOUT_MS));
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "post evt=%d failed (%d): подписчик увидит данные при следующем чтении", (int)evt, (int)err);
    }
}

static time_t now_time(void)
{
    return s_now ? s_now() : time(NULL);
}

// ---------------------------------------------------------------------------
// Сохранение состояния в NVS (шаги за сутки). Только по событиям, без таймеров.
// ---------------------------------------------------------------------------
#define STEPS_BLOB_VER 1
typedef struct {
    uint16_t ver;
    int16_t  day;
    uint32_t total;
    uint16_t buckets[STORE_STEP_BUCKETS];
} steps_blob_t;

static void steps_snapshot(steps_blob_t *b)      // вызывать под мьютексом
{
    b->ver = STEPS_BLOB_VER;
    b->day = (int16_t)s_steps.day;
    b->total = s_steps.total;
    memcpy(b->buckets, s_steps.buckets, sizeof(b->buckets));
}

static void steps_blob_write(const steps_blob_t *b)
{
    nvs_handle_t h;
    if (nvs_open(STORE_NVS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) return;
    if (nvs_set_blob(h, "steps", b, sizeof(*b)) == ESP_OK) nvs_commit(h);
    nvs_close(h);
}

void svc_store_load(void)
{
    steps_blob_t b;
    size_t len = sizeof(b);
    nvs_handle_t h;
    if (nvs_open(STORE_NVS_NAMESPACE, NVS_READONLY, &h) != ESP_OK) return;
    esp_err_t err = nvs_get_blob(h, "steps", &b, &len);
    nvs_close(h);
    if (err != ESP_OK || len != sizeof(b) || b.ver != STEPS_BLOB_VER) return;

    if (!lock()) return;
    // Смену суток проверит первый store_set_steps() с синхронным временем
    s_steps.day = b.day;
    s_steps.total = b.total;
    s_steps.saved_total = b.total;
    s_steps.offset = b.total;                    // датчик после перезагрузки считает с нуля
    s_steps.last_raw = -1;
    memcpy(s_steps.buckets, b.buckets, sizeof(b.buckets));
    s_steps.valid = true;
    unlock();
    ESP_LOGI(TAG, "restored %u steps (day %d)", (unsigned)b.total, (int)b.day);
}

void svc_store_flush(void)
{
    steps_blob_t b;
    if (!lock()) return;
    bool need = s_steps.valid && s_steps.total != s_steps.saved_total;
    if (need) {
        steps_snapshot(&b);
        s_steps.saved_total = s_steps.total;
    }
    unlock();
    if (need) steps_blob_write(&b);
}

bool svc_store_init(void)
{
    if (s_mtx == NULL) {
        s_mtx = xSemaphoreCreateMutexStatic(&s_mtx_storage);   // без кучи
    }
    return s_mtx != NULL;
}

void svc_store_set_time_source(time_t (*now)(void))
{
    s_now = now;
}

// ---------------------------------------------------------------------------
// Кольца: запись
// ---------------------------------------------------------------------------
static void terminate(notify_data *n)
{
    n->id[sizeof(n->id) - 1] = '\0';
    n->grp[sizeof(n->grp) - 1] = '\0';
    n->app[sizeof(n->app) - 1] = '\0';
    n->title[sizeof(n->title) - 1] = '\0';
    n->txt[sizeof(n->txt) - 1] = '\0';
}

static void put(ring_t *r, const notify_data *src, int32_t evt)
{
    if (src == NULL) return;
    notify_data n = *src;                          // 374 байта на стеке вызывающего потока
    terminate(&n);

    if (!lock()) return;
    if (n.id[0] != '\0') ring_remove(r, n.id, NULL);   // обновление существующего: новая копия станет самой свежей
    ring_push(r, &n);
    unlock();

    publish(evt, &n, sizeof(n));
}

static void del(ring_t *r, const char *id, const char *grp, int32_t evt)
{
    notify_del_data d;
    memset(&d, 0, sizeof(d));
    if (id)  strncpy(d.id, id, sizeof(d.id) - 1);
    if (grp) strncpy(d.grp, grp, sizeof(d.grp) - 1);

    if (!lock()) return;
    size_t removed = ring_remove(r, d.id, d.grp);
    unlock();

    if (removed > 0) publish(evt, &d, sizeof(d));
}

void store_put_notification(const notify_data *n) { put(&s_notif, n, EVT_STORE_NOTIFICATION_ADDED); }
void store_put_event(const notify_data *e)        { put(&s_event, e, EVT_STORE_EVENT_ADDED); }
void store_put_news(const notify_data *news)      { put(&s_news,  news, EVT_STORE_NEWS_ADDED); }

void store_del_notification(const char *id, const char *grp) { del(&s_notif, id, grp, EVT_STORE_NOTIFICATION_REMOVED); }
void store_del_event(const char *id, const char *grp)        { del(&s_event, id, grp, EVT_STORE_EVENT_REMOVED); }
void store_del_news(const char *id, const char *grp)         { del(&s_news,  id, grp, EVT_STORE_NEWS_REMOVED); }

// ---------------------------------------------------------------------------
// Снимки: запись
// ---------------------------------------------------------------------------
void store_set_steps(uint32_t raw, float intensity)
{
    struct tm tm_now;
    time_t t = now_time();
    localtime_r(&t, &tm_now);
    const bool synced = tm_now.tm_year >= TIME_VALID_YEAR;

    motion_step_data_t evt;
    steps_blob_t blob;
    bool changed, save;

    if (!lock()) return;

    bool new_day = false;
    if (synced && tm_now.tm_yday != s_steps.day) {
        if (s_steps.day != -1) {                       // настоящая смена суток: день начинается с нуля
            memset(s_steps.buckets, 0, sizeof(s_steps.buckets));
            s_steps.offset = -(int64_t)raw;
            s_steps.total = 0;
            new_day = true;
        }
        s_steps.day = tm_now.tm_yday;
    } else if (s_steps.last_raw >= 0 && raw < (uint64_t)s_steps.last_raw) {
        s_steps.offset += s_steps.last_raw;            // датчик перезапустился: продолжаем счёт
    }

    int64_t disp64 = s_steps.offset + (int64_t)raw;
    uint32_t disp = disp64 < 0 ? 0 : (disp64 > UINT32_MAX ? UINT32_MAX : (uint32_t)disp64);

    if (s_steps.valid && disp > s_steps.total) {
        uint32_t idx = synced ? (uint32_t)tm_now.tm_hour : 0;
        uint32_t sum = (uint32_t)s_steps.buckets[idx] + (disp - s_steps.total);
        s_steps.buckets[idx] = sum > UINT16_MAX ? UINT16_MAX : (uint16_t)sum;
    }
    changed = !s_steps.valid || disp != s_steps.total || new_day;
    s_steps.total = disp;
    s_steps.last_raw = raw;
    s_steps.intensity = intensity;
    s_steps.valid = true;
    evt.steps = disp;
    evt.intensity = intensity;

    // Политика записи в NVS: шаги +100, час реального времени, смена суток.
    if (s_steps.saved_at == 0 && synced) s_steps.saved_at = (int64_t)t;
    save = new_day ||
           (disp > s_steps.saved_total ? disp - s_steps.saved_total : s_steps.saved_total - disp) >= STORE_PERSIST_STEP_DELTA ||
           (synced && s_steps.saved_at != 0 && (int64_t)t - s_steps.saved_at >= STORE_PERSIST_PERIOD_S);
    if (save) {
        steps_snapshot(&blob);
        s_steps.saved_total = disp;
        if (synced) s_steps.saved_at = (int64_t)t;
    }

    unlock();
    if (save) steps_blob_write(&blob);
    if (changed) publish(EVT_STORE_STEPS_UPDATED, &evt, sizeof(evt));
}

void store_set_battery(int percent, float voltage)
{
    battery_data_t evt;
    bool publish_it;

    if (!lock()) return;
    s_bat.percent = percent;
    s_bat.voltage = voltage;
    s_bat_valid = true;
    // Сравниваем с последним ОПУБЛИКОВАННЫМ, иначе медленный дрейф не накопится до порога
    publish_it = !s_bat_pub_valid ||
                 (percent != s_bat_pub.percent) ||
                 (fabsf(voltage - s_bat_pub.voltage) >= STORE_BATTERY_VOLT_STEP);
    if (publish_it) {
        s_bat_pub = s_bat;
        s_bat_pub_valid = true;
    }
    evt = s_bat;
    unlock();

    if (publish_it) publish(EVT_STORE_BATTERY_UPDATED, &evt, sizeof(evt));
}

// Нормализованная копия: нулевые хвосты строки и неиспользуемых элементов parts[],
// нулевые байты выравнивания (память обнулена, поля присваиваются по одному) - иначе
// memcmp видел бы "изменение" там, где его нет.
static void weather_normalize(weather_report_t *dst, const weather_report_t *src)
{
    memset(dst, 0, sizeof(*dst));
    size_t n = strnlen(src->loc, sizeof(dst->loc) - 1);
    memcpy(dst->loc, src->loc, n);
    dst->ts = src->ts;

    dst->now.temp = src->now.temp;
    dst->now.feels = src->now.feels;
    dst->now.wind_x10 = src->now.wind_x10;
    dst->now.pressure_mm = src->now.pressure_mm;
    dst->now.cloud_pct = src->now.cloud_pct;
    dst->now.cond = src->now.cond;
    dst->now.prec_type = src->now.prec_type;
    dst->now.prec_strength_pct = src->now.prec_strength_pct;
    dst->now.valid = src->now.valid;
    dst->now.na = src->now.na;

    uint8_t cnt = src->parts_count < STORE_WEATHER_PARTS ? src->parts_count : STORE_WEATHER_PARTS;
    dst->parts_count = cnt;
    for (uint8_t i = 0; i < cnt; i++) {
        const weather_part_t *s = &src->parts[i];
        weather_part_t *d = &dst->parts[i];
        d->part = s->part;
        d->temp = s->temp;
        d->feels = s->feels;
        d->wind_x10 = s->wind_x10;
        d->pressure_mm = s->pressure_mm;
        d->prec_x10 = s->prec_x10;
        d->cloud_pct = s->cloud_pct;
        d->cond = s->cond;
        d->prec_prob_pct = s->prec_prob_pct;
        d->na = s->na;
    }
}

void store_set_weather_report(const weather_report_t *w)
{
    if (w == NULL) return;
    weather_report_t evt;
    weather_normalize(&evt, w);
    bool changed;

    if (!lock()) return;
    changed = !s_weather_valid || memcmp(&s_weather, &evt, sizeof(evt)) != 0;
    s_weather = evt;
    s_weather_valid = true;
    unlock();

    if (changed) publish(EVT_STORE_WEATHER_UPDATED, &evt, sizeof(evt));
}

void store_set_link(bool connected)
{
    bool changed;
    bool rssi_dropped = false;

    if (!lock()) return;
    changed = (s_link != connected);
    s_link = connected;
    if (!connected) {                       // RSSI без связи бессмыслен
        rssi_dropped = (s_rssi_pub != STORE_RSSI_NONE);
        s_rssi = STORE_RSSI_NONE;
        s_rssi_pub = STORE_RSSI_NONE;
    }
    unlock();

    if (changed) publish(EVT_STORE_LINK_UPDATED, &connected, sizeof(connected));
    if (rssi_dropped) {
        int8_t none = STORE_RSSI_NONE;
        publish(EVT_STORE_RSSI_UPDATED, &none, sizeof(none));
    }
}

void store_set_rssi(int8_t rssi_dbm)
{
    bool publish_it;

    if (!lock()) return;
    s_rssi = rssi_dbm;
    const bool was_none = (s_rssi_pub == STORE_RSSI_NONE);
    const bool is_none = (rssi_dbm == STORE_RSSI_NONE);
    if (was_none != is_none) {
        publish_it = true;                                       // связь появилась/пропала
    } else if (is_none) {
        publish_it = false;
    } else {
        int diff = rssi_dbm - s_rssi_pub;
        publish_it = (diff < 0 ? -diff : diff) >= STORE_RSSI_STEP;
    }
    if (publish_it) s_rssi_pub = rssi_dbm;
    unlock();

    if (publish_it) publish(EVT_STORE_RSSI_UPDATED, &rssi_dbm, sizeof(rssi_dbm));
}

void store_set_timer(const timer_state_t *t)
{
    if (t == NULL) return;
    timer_state_t evt = *t;
    bool changed;

    if (!lock()) return;
    changed = memcmp(&s_timer, &evt, sizeof(evt)) != 0;
    s_timer = evt;
    unlock();

    if (changed) publish(EVT_STORE_TIMER_UPDATED, &evt, sizeof(evt));
}

void store_set_stopwatch(const stopwatch_state_t *s)
{
    if (s == NULL) return;
    stopwatch_state_t evt = *s;
    bool changed;

    if (!lock()) return;
    changed = memcmp(&s_sw, &evt, sizeof(evt)) != 0;
    s_sw = evt;
    unlock();

    if (changed) publish(EVT_STORE_STOPWATCH_UPDATED, &evt, sizeof(evt));
}

void store_set_media(const media_data_t *m)
{
    if (m == NULL) return;
    media_data_t evt = *m;
    bool changed;

    if (!lock()) return;
    changed = !s_media_valid || memcmp(&s_media, &evt, sizeof(evt)) != 0;
    s_media = evt;
    s_media_valid = true;
    unlock();

    if (changed) publish(EVT_STORE_MEDIA_UPDATED, &evt, sizeof(evt));
}

void store_set_phone_status(const phone_status_data_t *p)
{
    if (p == NULL) return;
    phone_status_data_t evt = *p;
    bool changed;

    if (!lock()) return;
    changed = !s_phone_valid || memcmp(&s_phone, &evt, sizeof(evt)) != 0;
    s_phone = evt;
    s_phone_valid = true;
    unlock();

    if (changed) publish(EVT_STORE_PHONE_STATUS_UPDATED, &evt, sizeof(evt));
}

// ---------------------------------------------------------------------------
// Чтение
// ---------------------------------------------------------------------------
static size_t get_ring(ring_t *r, notify_data *out, size_t max_count)
{
    if (!lock()) return 0;
    size_t n = ring_copy_out(r, out, max_count);
    unlock();
    return n;
}

static size_t count_ring(ring_t *r)
{
    if (!lock()) return 0;
    size_t n = r->count;
    unlock();
    return n;
}

size_t store_get_notifications(notify_data *out, size_t max_count) { return get_ring(&s_notif, out, max_count); }
size_t store_get_events(notify_data *out, size_t max_count)        { return get_ring(&s_event, out, max_count); }
size_t store_get_news(notify_data *out, size_t max_count)          { return get_ring(&s_news, out, max_count); }

size_t store_count_notifications(void) { return count_ring(&s_notif); }
size_t store_count_events(void)        { return count_ring(&s_event); }
size_t store_count_news(void)          { return count_ring(&s_news); }

uint32_t store_get_step_count(void)
{
    if (!lock()) return 0;
    uint32_t v = s_steps.total;
    unlock();
    return v;
}

bool store_get_steps(motion_step_data_t *out)
{
    if (out == NULL || !lock()) return false;
    bool ok = s_steps.valid;
    if (ok) {
        out->steps = s_steps.total;
        out->intensity = s_steps.intensity;
    }
    unlock();
    return ok;
}

void store_get_step_buckets(uint16_t out[STORE_STEP_BUCKETS])
{
    if (out == NULL) return;
    if (!lock()) { memset(out, 0, STORE_STEP_BUCKETS * sizeof(uint16_t)); return; }
    memcpy(out, s_steps.buckets, sizeof(s_steps.buckets));
    unlock();
}

bool store_get_battery(battery_data_t *out)
{
    if (out == NULL || !lock()) return false;
    bool ok = s_bat_valid;
    if (ok) *out = s_bat;
    unlock();
    return ok;
}

bool store_get_weather_report(weather_report_t *out)
{
    if (out == NULL || !lock()) return false;
    bool ok = s_weather_valid;
    if (ok) *out = s_weather;
    unlock();
    return ok;
}

bool store_get_link(void)
{
    if (!lock()) return false;
    bool v = s_link;
    unlock();
    return v;
}

bool store_get_rssi(int8_t *out)
{
    if (out == NULL || !lock()) return false;
    bool ok = (s_rssi != STORE_RSSI_NONE);
    if (ok) *out = s_rssi;
    unlock();
    return ok;
}

void store_get_timer(timer_state_t *out)
{
    if (out == NULL) return;
    if (!lock()) { memset(out, 0, sizeof(*out)); return; }
    *out = s_timer;
    unlock();
}

void store_get_stopwatch(stopwatch_state_t *out)
{
    if (out == NULL) return;
    if (!lock()) { memset(out, 0, sizeof(*out)); return; }
    *out = s_sw;
    unlock();
}

bool store_get_media(media_data_t *out)
{
    if (out == NULL || !lock()) return false;
    bool ok = s_media_valid;
    if (ok) *out = s_media;
    unlock();
    return ok;
}

bool store_get_phone_status(phone_status_data_t *out)
{
    if (out == NULL || !lock()) return false;
    bool ok = s_phone_valid;
    if (ok) *out = s_phone;
    unlock();
    return ok;
}

// ---------------------------------------------------------------------------
// Порционный доступ по виду кольца
// ---------------------------------------------------------------------------
static ring_t *ring_by_kind(store_ring_t k)
{
    switch (k) {
    case STORE_RING_NOTIFY: return &s_notif;
    case STORE_RING_EVENT:  return &s_event;
    case STORE_RING_NEWS:   return &s_news;
    }
    return NULL;
}

size_t store_ring_count(store_ring_t k)
{
    ring_t *r = ring_by_kind(k);
    return r ? count_ring(r) : 0;
}

size_t store_ring_read(store_ring_t k, size_t first, notify_data *out, size_t max_count)
{
    ring_t *r = ring_by_kind(k);
    if (!r || !out || max_count == 0 || !lock()) return 0;
    size_t n = 0;
    while (n < max_count && first + n < r->count) {
        out[n] = *ring_at(r, first + n);
        n++;
    }
    unlock();
    return n;
}

void store_ring_del(store_ring_t k, const char *id, const char *grp)
{
    switch (k) {
    case STORE_RING_NOTIFY: store_del_notification(id, grp); break;
    case STORE_RING_EVENT:  store_del_event(id, grp);        break;
    case STORE_RING_NEWS:   store_del_news(id, grp);         break;
    }
}
