#include "svc_config.h"

#include <string.h>

#include "app_events.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"

static const char *TAG = "SVC_CONFIG";

#define NVS_NAMESPACE "cfg"

typedef enum { T_U8, T_U16, T_I8 } cfg_type_t;

typedef struct {
    const char *name;     // имя в NVS (без "CFG_")
    cfg_type_t type;
    int32_t min, max, def;
} cfg_meta_t;

#define T_U8_   T_U8
#define T_U16_  T_U16
#define T_I8_   T_I8

static const cfg_meta_t META[CFG__COUNT] = {
#define X(id, type, mn, mx, def) [id] = { #id + 4, T_##type, (mn), (mx), (def) },
    CONFIG_KEYS(X)
#undef X
};

_Static_assert(CFG__COUNT <= 32, "dirty mask is 32 bit");

// Значения по умолчанию доступны сразу, до init
static int32_t s_val[CFG__COUNT] = {
#define X(id, type, mn, mx, def) [id] = (def),
    CONFIG_KEYS(X)
#undef X
};

static uint32_t s_dirty;
static bool s_inited;
static StaticSemaphore_t s_mtx_storage;
static SemaphoreHandle_t s_mtx;
static esp_timer_handle_t s_flush_timer;
static bool s_flush_armed;

static bool lock(void)   { return s_mtx && xSemaphoreTake(s_mtx, pdMS_TO_TICKS(200)) == pdTRUE; }
static void unlock(void) { xSemaphoreGive(s_mtx); }

static int32_t clamp(const cfg_meta_t *m, int32_t v)
{
    return v < m->min ? m->min : (v > m->max ? m->max : v);
}

esp_err_t svc_config_flush(void)
{
    uint32_t mask;
    int32_t snapshot[CFG__COUNT];

    if (!lock()) return ESP_FAIL;
    mask = s_dirty;
    s_dirty = 0;
    s_flush_armed = false;
    memcpy(snapshot, s_val, sizeof(snapshot));
    unlock();

    if (mask == 0) return ESP_OK;
    if (s_flush_timer) esp_timer_stop(s_flush_timer);

    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nvs_open failed: %d", (int)err);
        if (lock()) { s_dirty |= mask; unlock(); }       // не теряем изменения
        return err;
    }
    for (int k = 0; k < CFG__COUNT; k++) {
        if (mask & (1u << k)) nvs_set_i32(h, META[k].name, snapshot[k]);
    }
    err = nvs_commit(h);
    nvs_close(h);
    ESP_LOGI(TAG, "flushed 0x%x to NVS (%d)", (unsigned)mask, (int)err);
    return err;
}

static void flush_timer_cb(void *arg)
{
    (void)arg;
    svc_config_flush();
}

esp_err_t svc_config_init(void)
{
    if (s_inited) return ESP_OK;
    s_mtx = xSemaphoreCreateMutexStatic(&s_mtx_storage);

    const esp_timer_create_args_t args = { .callback = flush_timer_cb, .name = "cfg_flush" };
    esp_timer_create(&args, &s_flush_timer);

    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &h);
    if (err == ESP_OK) {
        for (int k = 0; k < CFG__COUNT; k++) {
            int32_t v;
            if (nvs_get_i32(h, META[k].name, &v) == ESP_OK) s_val[k] = clamp(&META[k], v);
        }
        nvs_close(h);
    } else {
        ESP_LOGW(TAG, "nvs_open failed (%d): working with defaults", (int)err);
    }
    s_inited = true;
    return ESP_OK;
}

static void set_value(cfg_key_t key, int32_t v)
{
    if ((unsigned)key >= CFG__COUNT) return;
    v = clamp(&META[key], v);

    bool changed = false;
    if (lock()) {
        if (s_val[key] != v) {
            s_val[key] = v;
            s_dirty |= (1u << key);
            changed = true;
            if (s_inited && s_flush_timer && !s_flush_armed) {
                s_flush_armed = true;
                esp_timer_start_once(s_flush_timer, (uint64_t)SVC_CONFIG_FLUSH_DELAY_MS * 1000);
            } else if (s_flush_armed && s_flush_timer) {
                esp_timer_stop(s_flush_timer);            // сдвигаем окно: пишем после ПОСЛЕДНЕГО изменения
                esp_timer_start_once(s_flush_timer, (uint64_t)SVC_CONFIG_FLUSH_DELAY_MS * 1000);
            }
        }
        unlock();
    }
    if (changed) {
        svc_config_changed_t evt = { .key = key, .value = v };
        esp_event_post(APP_EVENTS, EVT_CONFIG_CHANGED, &evt, sizeof(evt), pdMS_TO_TICKS(20));
    }
}

static int32_t get_value(cfg_key_t key, cfg_type_t want)
{
    if ((unsigned)key >= CFG__COUNT) return 0;
    if (META[key].type != want) ESP_LOGW(TAG, "type mismatch for %s", META[key].name);
    return s_val[key];     // выровненное int32: чтение атомарно, мьютекс не нужен
}

void svc_config_reset(cfg_key_t key)
{
    if ((unsigned)key < CFG__COUNT) set_value(key, META[key].def);
}

uint8_t  svc_config_get_u8(cfg_key_t k)    { return (uint8_t)get_value(k, T_U8); }
uint16_t svc_config_get_u16(cfg_key_t k)   { return (uint16_t)get_value(k, T_U16); }
int8_t   svc_config_get_i8(cfg_key_t k)    { return (int8_t)get_value(k, T_I8); }
bool     svc_config_get_bool(cfg_key_t k)  { return get_value(k, T_U8) != 0; }

void svc_config_set_u8(cfg_key_t k, uint8_t v)    { set_value(k, v); }
void svc_config_set_u16(cfg_key_t k, uint16_t v)  { set_value(k, v); }
void svc_config_set_i8(cfg_key_t k, int8_t v)     { set_value(k, v); }
void svc_config_set_bool(cfg_key_t k, bool v)     { set_value(k, v ? 1 : 0); }
