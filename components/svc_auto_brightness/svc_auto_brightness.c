#include "svc_auto_brightness.h"

#include <stdlib.h>

#include "bsp_display.h"
#include "drv_phtrz.h"
#include "esp_log.h"
#include "esp_timer.h"

/*
 * Автояркость с минимальным энергопотреблением.
 *
 *  - Нет задачи и нет постоянного опроса: один esp_timer "one-shot", который
 *    перевзводится после каждого замера.
 *  - Замеры идут ТОЛЬКО пока экран бодрствует и автояркость включена. В AOD/сне,
 *    при выключенной автояркости таймер остановлен - ноль пробуждений.
 *  - Адаптивный период: 2 с после изменения света, затем 5 с и 10 с, пока свет
 *    стабилен. Любое заметное изменение возвращает быстрый период.
 *  - Сглаживание (EMA 1/4) и гистерезис (>=2%), чтобы не дёргать дисплей
 *    командами из-за шума.
 *  - При пробуждении экрана сразу применяется последняя яркость, а через 150 мс
 *    делается свежий замер.
 */

static const char *TAG = "AUTO_BRI";

// ---- калибровка (напряжение датчика в мВ -> яркость %) ----
#define BRIGHTNESS_LOW_VALUE     300
#define BRIGHTNESS_LOW_PERCENT   2
#define BRIGHTNESS_HIGH_VALUE    1700
#define BRIGHTNESS_HIGH_PERCENT  50
#define BRIGHTNESS_MAX_LIMIT     95
#define BRIGHTNESS_MIN_LIMIT     1
#define BRIGHTNESS_HYSTERESIS    2

// ---- периоды ----
#define PERIOD_FAST_MS     2000
#define PERIOD_MEDIUM_MS   5000
#define PERIOD_SLOW_MS     10000
#define RESUME_DELAY_MS    150

static esp_timer_handle_t s_timer = NULL;
static volatile bool s_enabled = true;
static volatile bool s_suspended = false;
static volatile int s_current = 20;
static int s_ema = -1;
static uint8_t s_stable = 0;

static int calculate_brightness(int mv)
{
    if (mv <= BRIGHTNESS_LOW_VALUE) return BRIGHTNESS_MIN_LIMIT;
    if (mv >= BRIGHTNESS_HIGH_VALUE) {
        int b = BRIGHTNESS_HIGH_PERCENT + (mv - BRIGHTNESS_HIGH_VALUE) / 100;
        return b > BRIGHTNESS_MAX_LIMIT ? BRIGHTNESS_MAX_LIMIT : b;
    }
    return BRIGHTNESS_LOW_PERCENT +
           (mv - BRIGHTNESS_LOW_VALUE) * (BRIGHTNESS_HIGH_PERCENT - BRIGHTNESS_LOW_PERCENT) /
               (BRIGHTNESS_HIGH_VALUE - BRIGHTNESS_LOW_VALUE);
}

static inline bool active(void) { return s_enabled && !s_suspended; }

static uint32_t period_for_stable(uint8_t n)
{
    if (n < 3) return PERIOD_FAST_MS;
    if (n < 8) return PERIOD_MEDIUM_MS;
    return PERIOD_SLOW_MS;
}

static void arm(uint32_t ms)
{
    if (!s_timer) return;
    esp_timer_stop(s_timer);                        // ошибка "не запущен" игнорируется
    esp_timer_start_once(s_timer, (uint64_t)ms * 1000ULL);
}

static void timer_cb(void *arg)
{
    if (!active()) return;                          // не перевзводимся - таймер "засыпает"

    int mv = 0;
    if (drv_phtrz_get_data(&mv)) {
        s_ema = (s_ema < 0) ? mv : (s_ema * 3 + mv) / 4;
        int b = calculate_brightness(s_ema);
        if (abs(b - s_current) >= BRIGHTNESS_HYSTERESIS) {
            s_current = b;
            bsp_display_set_brightness((uint8_t)b);
            s_stable = 0;
            ESP_LOGD(TAG, "brightness %d%% (avg=%d mV)", b, s_ema);
        } else if (s_stable < 255) {
            s_stable++;
        }
    }
    if (active()) arm(period_for_stable(s_stable));
}

// ---------------------------------------------------------------------------
void svc_auto_brightness_start(void)
{
    if (s_timer) {
        ESP_LOGW(TAG, "already running");
        return;
    }
    const esp_timer_create_args_t a = { .callback = timer_cb, .name = "auto_bri" };
    if (esp_timer_create(&a, &s_timer) != ESP_OK) {
        ESP_LOGE(TAG, "esp_timer_create failed");
        return;
    }
    s_ema = -1;
    s_stable = 0;
    if (active()) arm(RESUME_DELAY_MS);
    ESP_LOGI(TAG, "started (adaptive %d..%d ms, only while screen awake)", PERIOD_FAST_MS, PERIOD_SLOW_MS);
}

void svc_auto_brightness_stop(void)
{
    s_enabled = false;
    s_suspended = false;
    if (s_timer) {
        esp_timer_stop(s_timer);
        esp_timer_delete(s_timer);
        s_timer = NULL;
    }
}

int svc_auto_brightness_get_current(void) { return s_current; }

void svc_auto_brightness_set_enabled(bool enabled)
{
    s_enabled = enabled;
    if (!s_timer) return;
    if (enabled && !s_suspended) {
        s_ema = -1;
        s_stable = 0;
        arm(RESUME_DELAY_MS);
    } else {
        esp_timer_stop(s_timer);                    // выключено - нулевое потребление
    }
    ESP_LOGI(TAG, "%s", enabled ? "ENABLED" : "DISABLED");
}

bool svc_auto_brightness_is_enabled(void) { return s_enabled; }

void svc_auto_brightness_suspend(void)
{
    s_suspended = true;
    if (s_timer) esp_timer_stop(s_timer);           // экран спит - замеров нет
}

void svc_auto_brightness_resume(bool force_update)
{
    s_suspended = false;
    if (!s_enabled || !s_timer) return;

    if (force_update && s_current > 0) {
        bsp_display_set_brightness((uint8_t)s_current);   // сразу вернуть последнюю яркость
    }
    s_ema = -1;                                     // свежий замер без "хвоста" от прошлого
    s_stable = 0;
    arm(RESUME_DELAY_MS);
}

bool svc_auto_brightness_is_suspended(void) { return s_suspended; }