#include "svc_timeutils.h"

#include <string.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "svc_vibro.h"

static const char *TAG = "SVC_TIMEUTILS";

static esp_timer_handle_t s_timer_h = NULL;

static void timer_expired_cb(void *arg)
{
    (void)arg;
    timer_state_t t;
    store_get_timer(&t);
    if (!t.running) return;                                   // отменён одновременно со срабатыванием
    if (esp_timer_get_time() + 50000 < t.end_us) return;      // устаревший колбэк прежнего запуска

    t.running = false;
    store_set_timer(&t);
    svc_vibro_send_event(VIBRATION_EVENT_DOUBLE_LONG, LEVEL_HIGH, DURATION_LONG);
    ESP_LOGI(TAG, "Timer finished");
}

void svc_timeutils_init(void)
{
    if (s_timer_h) return;
    const esp_timer_create_args_t args = { .callback = timer_expired_cb, .name = "user_timer" };
    esp_timer_create(&args, &s_timer_h);
}

// ---------------------------------------------------------------------------
// Таймер
// ---------------------------------------------------------------------------
bool svc_timer_start(uint32_t seconds)
{
    if (seconds == 0) return false;
    svc_timeutils_init();

    timer_state_t t;
    memset(&t, 0, sizeof(t));
    t.running = true;
    t.total_sec = seconds;
    t.end_us = esp_timer_get_time() + (int64_t)seconds * 1000000;

    esp_timer_stop(s_timer_h);                                // перезапуск, если уже шёл
    store_set_timer(&t);
    esp_timer_start_once(s_timer_h, (uint64_t)seconds * 1000000);
    return true;
}

void svc_timer_cancel(void)
{
    if (s_timer_h) esp_timer_stop(s_timer_h);
    timer_state_t t;
    store_get_timer(&t);
    if (!t.running) return;
    t.running = false;
    store_set_timer(&t);
}

int32_t svc_timer_remaining_sec(void)
{
    timer_state_t t;
    store_get_timer(&t);
    if (!t.running) return 0;
    int64_t left = t.end_us - esp_timer_get_time();
    if (left <= 0) return 0;
    return (int32_t)((left + 999999) / 1000000);
}

// ---------------------------------------------------------------------------
// Секундомер
// ---------------------------------------------------------------------------
int64_t svc_sw_elapsed_us(void)
{
    stopwatch_state_t s;
    store_get_stopwatch(&s);
    if (s.state == STORE_SW_RUNNING) return s.accumulated_us + (esp_timer_get_time() - s.start_us);
    return s.accumulated_us;
}

void svc_sw_start(void)
{
    stopwatch_state_t s;
    store_get_stopwatch(&s);
    if (s.state != STORE_SW_IDLE) return;
    memset(&s, 0, sizeof(s));
    s.state = STORE_SW_RUNNING;
    s.start_us = esp_timer_get_time();
    store_set_stopwatch(&s);
}

void svc_sw_pause(void)
{
    stopwatch_state_t s;
    store_get_stopwatch(&s);
    if (s.state != STORE_SW_RUNNING) return;
    s.accumulated_us += esp_timer_get_time() - s.start_us;
    s.start_us = 0;
    s.state = STORE_SW_PAUSED;
    store_set_stopwatch(&s);
}

void svc_sw_resume(void)
{
    stopwatch_state_t s;
    store_get_stopwatch(&s);
    if (s.state != STORE_SW_PAUSED) return;
    s.start_us = esp_timer_get_time();
    s.state = STORE_SW_RUNNING;
    store_set_stopwatch(&s);
}

void svc_sw_reset(void)
{
    stopwatch_state_t s;
    store_get_stopwatch(&s);
    if (s.state != STORE_SW_PAUSED) return;
    memset(&s, 0, sizeof(s));
    store_set_stopwatch(&s);
}

bool svc_sw_lap(void)
{
    stopwatch_state_t s;
    store_get_stopwatch(&s);
    if (s.state != STORE_SW_RUNNING) return false;
    uint32_t ms = (uint32_t)((s.accumulated_us + (esp_timer_get_time() - s.start_us)) / 1000);
    if (s.lap_count == STORE_LAPS_MAX) {                      // кольцо: самый старый круг вытесняется
        memmove(&s.lap_ms[0], &s.lap_ms[1], (STORE_LAPS_MAX - 1) * sizeof(s.lap_ms[0]));
        s.lap_count--;
    }
    s.lap_ms[s.lap_count++] = ms;
    s.laps_total++;
    store_set_stopwatch(&s);
    return true;
}
