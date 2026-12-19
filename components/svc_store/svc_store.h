#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#include "app_events.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @file svc_store.h
 * @brief Пассивное хранилище данных приложения.
 *
 * Принципы:
 *  - Только обычная (внутренняя) RAM, статические массивы: ни malloc, ни PSRAM.
 *  - Нет своей задачи и нет таймеров: код выполняется в контексте вызывающего
 *    (BLE-хост, сервисы датчиков, LVGL), энергию хранилище само не тратит.
 *  - Запись и чтение - под мьютексом; читатель получает КОПИЮ.
 *  - После записи (мьютекс уже отпущен) публикуется событие EVT_STORE_* в
 *    APP_EVENTS. Снимки (батарея, RSSI, погода, медиа...) публикуются только
 *    если значение реально изменилось - лишних пробуждений UI нет.
 *
 * Контракт для экранов: create() = прочитать store_get_*() и подписаться на
 * EVT_STORE_*; destroy() = отписаться. Данные от телефона, пришедшие, когда
 * экрана нет, не теряются.
 */

// ---- ёмкости колец (можно переопределить -DSTORE_NOTIFY_CAP=... в CMake) ----
#ifndef STORE_NOTIFY_CAP
#define STORE_NOTIFY_CAP   50
#endif
#ifndef STORE_EVENT_CAP
#define STORE_EVENT_CAP    30
#endif
#ifndef STORE_NEWS_CAP
#define STORE_NEWS_CAP     30
#endif

#define STORE_STEP_BUCKETS 24            // шаги по часам текущих суток
#define STORE_RSSI_NONE    INT8_MIN

// Сохранение шагов в NVS: при приросте на 100, раз в час (по часам RTC, без таймера) и в svc_store_flush()
#define STORE_PERSIST_STEP_DELTA 100
#define STORE_PERSIST_PERIOD_S   3600
#define STORE_NVS_NAMESPACE      "store"      // телефон не подключён / RSSI неизвестен

// Гистерезис публикации (меньше изменений - меньше событий - меньше работы UI)
#define STORE_BATTERY_VOLT_STEP  0.05f   // В
#define STORE_RSSI_STEP          6       // дБ

// ---------------------------------------------------------------------------
// Погода (источник - пакет "weather" от телефона, ТЗ п. 1.2 / 2.1)
// ---------------------------------------------------------------------------
// Поля, которых не было в пакете, равны 0, а в маске `na` выставлен соответствующий бит:
// экран показывает для них «—» (0 °C и «нет данных» иначе не различить).
#define WEATHER_NA_TEMP     0x01
#define WEATHER_NA_FEELS    0x02
#define WEATHER_NA_WIND     0x04
#define WEATHER_NA_PRESSURE 0x08
#define WEATHER_NA_CLOUD    0x10
#define WEATHER_NA_COND     0x20
#define WEATHER_NA_PREC     0x40   // now: нет типа осадков; part: нет количества осадков
#define WEATHER_NA_PROB     0x80   // now: нет силы осадков; part: нет вероятности осадков

#define WEATHER_COND_MAX      11   // коды условий 0..11
#define WEATHER_COND_UNKNOWN   3   // неизвестный код показываем как «Пасмурно»

typedef struct {
    int16_t  temp, feels;        // °C
    uint16_t wind_x10;           // м/с * 10
    uint16_t pressure_mm;
    uint8_t  cloud_pct, cond, prec_type, prec_strength_pct;
    bool     valid;              // в пакете был блок "c"
    uint8_t  na;                 // WEATHER_NA_*: каких полей в пакете не было
} weather_now_t;

typedef struct {
    uint8_t  part;               // 0..3: ночь, утро, день, вечер
    int16_t  temp, feels;
    uint16_t wind_x10, pressure_mm;
    uint16_t prec_x10;           // мм * 10
    uint8_t  cloud_pct, cond, prec_prob_pct;
    uint8_t  na;                 // WEATHER_NA_*
} weather_part_t;

#define STORE_WEATHER_PARTS 4
typedef struct {
    char     loc[44];
    uint32_t ts;                 // локальное время наблюдения
    weather_now_t now;
    uint8_t  parts_count;
    weather_part_t parts[STORE_WEATHER_PARTS];
} weather_report_t;              // 128 байт

// Таймер обратного отсчёта. Время - монотонное esp_timer_get_time() (мкс с загрузки).
typedef struct {
    bool running;
    uint32_t total_sec;      // заданная длительность
    int64_t end_us;          // момент окончания по esp_timer_get_time()
} timer_state_t;

// Секундомер: прошедшее = accumulated_us (+ now - start_us, если RUNNING). Тиков нет.
typedef enum { STORE_SW_IDLE = 0, STORE_SW_RUNNING, STORE_SW_PAUSED } store_sw_state_t;
#define STORE_LAPS_MAX 20
typedef struct {
    uint8_t state;                       // store_sw_state_t
    uint8_t lap_count;                   // сколько кругов хранится (<= STORE_LAPS_MAX)
    uint16_t laps_total;                 // сколько кругов сделано всего (для нумерации)
    int64_t start_us;                    // момент старта/возобновления
    int64_t accumulated_us;              // накоплено до текущего старта
    uint32_t lap_ms[STORE_LAPS_MAX];     // общее время на момент каждого круга
} stopwatch_state_t;

/** Создаёт мьютекс. Идемпотентна. Вызвать один раз в app_main ДО запуска BLE и UI. */
bool svc_store_init(void);

/** Подгружает сохранённое состояние (шаги за сутки) из NVS. После nvs_flash_init() и svc_store_init(). */
void svc_store_load(void);

/** Сохраняет несохранённое состояние немедленно: вызвать перед глубоким сном / выключением. */
void svc_store_flush(void);

// ---------------------------------------------------------------------------
// ЗАПИСЬ (BLE-обработчики, сервисы датчиков)
// ---------------------------------------------------------------------------

/** Добавляет запись в кольцо (самая старая вытесняется). Если запись с таким же
 *  непустым id уже есть, она заменяется и становится самой новой. */
void store_put_notification(const notify_data *n);
void store_put_event(const notify_data *e);
void store_put_news(const notify_data *news);

/** Удаляет по группе (если grp непустой - ВСЕ записи группы), иначе по id.
 *  Событие REMOVED публикуется только если что-то действительно удалено. */
void store_del_notification(const char *id, const char *grp);
void store_del_event(const char *id, const char *grp);
void store_del_news(const char *id, const char *grp);

/** raw - сырой счётчик шагов датчика (растёт с его старта). Хранилище само ведёт шаги
 *  за сутки: прирост кладётся в корзину текущего часа, при смене суток всё обнуляется,
 *  при перезапуске датчика (raw упал) счёт продолжается, после перезагрузки - с сохранённого значения. */
void store_set_steps(uint32_t raw, float intensity);
void store_set_battery(int percent, float voltage);
/** Сохраняет отчёт о погоде. Дедуп по memcmp нормализованной копии: событие
 *  EVT_STORE_WEATHER_UPDATED (с копией weather_report_t) - только если отчёт изменился. */
void store_set_weather_report(const weather_report_t *w);
void store_set_link(bool connected);                    // BLE-связь с телефоном; при false RSSI сбрасывается
void store_set_rssi(int8_t rssi_dbm);                   // STORE_RSSI_NONE = нет связи
void store_set_timer(const timer_state_t *t);
void store_set_stopwatch(const stopwatch_state_t *s);
void store_set_media(const media_data_t *m);
void store_set_phone_status(const phone_status_data_t *p);

// ---------------------------------------------------------------------------
// ЧТЕНИЕ (экран при create()). Всё - копии под мьютексом.
// ---------------------------------------------------------------------------

/** Копирует до max_count записей в out в ХРОНОЛОГИЧЕСКОМ порядке (старые первыми,
 *  чтобы последовательные card_feed_add дали ту же ленту, что и вживую).
 *  Если записей больше max_count - возвращаются самые новые. Возврат - число записей. */
size_t store_get_notifications(notify_data *out, size_t max_count);
size_t store_get_events(notify_data *out, size_t max_count);
size_t store_get_news(notify_data *out, size_t max_count);

/** Порционное чтение кольца для наполнения ленты без больших буферов на стеке:
 *  first - логический индекс от самой старой записи. Возврат - число скопированных. */
typedef enum { STORE_RING_NOTIFY, STORE_RING_EVENT, STORE_RING_NEWS } store_ring_t;
size_t store_ring_count(store_ring_t ring);
size_t store_ring_read(store_ring_t ring, size_t first, notify_data *out, size_t max_count);
/** Удаление по id из любого кольца (для смахнутой карточки). */
void store_ring_del(store_ring_t ring, const char *id, const char *grp);

size_t store_count_notifications(void);
size_t store_count_events(void);
size_t store_count_news(void);

uint32_t store_get_step_count(void);
bool     store_get_steps(motion_step_data_t *out);                 // false - шагов ещё не было
void     store_get_step_buckets(uint16_t out[STORE_STEP_BUCKETS]);

bool store_get_battery(battery_data_t *out);                      // false - ещё не измеряли
bool store_get_weather_report(weather_report_t *out);             // false - данных ещё нет
bool store_get_link(void);                                        // true - телефон подключён
bool store_get_rssi(int8_t *out);                                 // false - нет связи
void store_get_timer(timer_state_t *out);                         // нет данных -> нулевое состояние (IDLE)
void store_get_stopwatch(stopwatch_state_t *out);
bool store_get_media(media_data_t *out);
bool store_get_phone_status(phone_status_data_t *out);

/** Источник времени (по умолчанию time(NULL)). Нужен тестам и RTC-драйверу. */
void svc_store_set_time_source(time_t (*now)(void));

#ifdef __cplusplus
}
#endif
