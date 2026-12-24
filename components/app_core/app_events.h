#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_event.h"
#include <stdint.h>

ESP_EVENT_DECLARE_BASE(APP_EVENTS);

#define ACTION_MEDIA_PLAY_PAUSE 0x10
#define ACTION_MEDIA_NEXT       0x11
#define ACTION_MEDIA_PREV       0x12
#define ACTION_MEDIA_SEEK_BACK  0x13   // перемотка назад на 15 с
#define ACTION_MEDIA_SEEK_FWD   0x14   // перемотка вперёд на 15 с
#define ACTION_MEDIA_VOL_UP     0x15   // громкость +
#define ACTION_MEDIA_VOL_DOWN   0x16   // громкость -

// Служебные коды (часы -> приложение), см. BleProtocol.kt
#define ACTION_SCREEN_PLAYER_OPENED 0x20   // экран плеера открыт: приложение начинает слать позицию трека
#define ACTION_SCREEN_PLAYER_CLOSED 0x21   // экран плеера закрыт: приложение перестаёт слать позицию
#define ACTION_WATCH_STORE_EMPTY    0x22   // в хранилище нет ни новостей, ни событий (после перезагрузки): прислать заново

typedef enum {
    EVT_NEW_NOTIFY,
    EVT_BATTERY_UPDATED,
    EVT_BLE_TIME_SYNCED,
    EVT_LIGHT_UPDATED,
    EVT_MOTION_STEP_UPDATED,
    EVT_MOTION_WRIST_RAISE,
    EVT_MOTION_WRIST_SLEEP,
    EVT_BLE_NOTIFY_RX,
    EVT_BLE_NOTIFY_DEL,
    EVT_VIBRO_STATE_CHANGED,
    EVT_TEMP_UPDATED,
    EVT_BLE_SHOW_PIN,
    EVT_BLE_CLOSE_PIN,

    EVT_BLE_EVENT_RX,     // новое событие календаря -> notify_data (переиспользуем структуру)
    EVT_BLE_EVENT_DEL,    // удаление события -> notify_del_data
    EVT_BLE_NEWS_RX,      // новость -> notify_data
    EVT_BLE_MEDIA_UPDATED,      // обновление состояния плеера -> media_data_t
    EVT_BLE_PHONE_STATUS_UPDATED, // статус телефона -> phone_status_data_t

    // --- События хранилища (svc_store публикует их ПОСЛЕ записи в кольцо/снимок) ---
    EVT_STORE_NOTIFICATION_ADDED,    // -> notify_data (копия записанного)
    EVT_STORE_NOTIFICATION_REMOVED,  // -> notify_del_data (что удалено; при grp - вся группа)
    EVT_STORE_EVENT_ADDED,           // -> notify_data
    EVT_STORE_EVENT_REMOVED,         // -> notify_del_data
    EVT_STORE_NEWS_ADDED,            // -> notify_data
    EVT_STORE_NEWS_REMOVED,          // -> notify_del_data
    EVT_STORE_STEPS_UPDATED,         // -> motion_step_data_t
    EVT_STORE_BATTERY_UPDATED,       // -> battery_data_t (только при заметном изменении)
    EVT_STORE_WEATHER_UPDATED,       // -> weather_report_t (см. svc_store.h)
    EVT_STORE_RSSI_UPDATED,          // -> int8_t (dBm; INT8_MIN = телефон не подключён)
    EVT_STORE_MEDIA_UPDATED,         // -> media_data_t
    EVT_STORE_PHONE_STATUS_UPDATED,  // -> phone_status_data_t
    EVT_STORE_LINK_UPDATED,          // -> bool (BLE-связь с телефоном есть / нет)
    EVT_STORE_TIMER_UPDATED,         // -> timer_state_t (см. svc_store.h)
    EVT_STORE_STOPWATCH_UPDATED,     // -> stopwatch_state_t

    // --- Настройки (svc_config) ---
    EVT_CONFIG_CHANGED,              // -> svc_config_changed_t {key, value}; только при реальном изменении

    // --- USB (svc_usb, ТЗ п. 5.1) ---
    EVT_USB_PLUGGED,                 // кабель подключён (после антидребезга 300 мс) -> svc_usb_plug_info_t
    EVT_USB_UNPLUGGED,               // кабель отключён
    EVT_USB_MSC_STATE,               // -> svc_usb_msc_status_t: ход режима «USB-диск» (ТЗ п. 5.3)
} app_event_id_t;

// Данные, которые летят вместе с событием
typedef struct {
    int percent;
    float voltage;
} battery_data_t;

typedef struct {
    char pin[7];
} ble_pin_event_data_t;

typedef struct {
    int value;
} lighting_data_t;

typedef struct {
    float temp;
    float delta;
} temperature_data_t;

typedef enum {
    VIBRATION_EVENT_NONE = 0,

    VIBRATION_EVENT_ON,
    VIBRATION_EVENT_OFF,

    VIBRATION_EVENT_SINGLE_SHORT,
    VIBRATION_EVENT_DOUBLE_SHORT,
    VIBRATION_EVENT_TRIPLE_SHORT,

    VIBRATION_EVENT_SINGLE_LONG,
    VIBRATION_EVENT_DOUBLE_LONG,
    VIBRATION_EVENT_TRIPLE_LONG,

    VIBRATION_EVENT_SHORT_AND_LONG,
    VIBRATION_EVENT_LONG_AND_SHORT,

    VIBRATION_EVENT_ENABLE,
    VIBRATION_EVENT_DISABLE
} vibro_event_t;

typedef enum { LEVEL_ZERO = 0, LEVEL_LOW = 40, LEVEL_MEDIUM = 65, LEVEL_HIGH = 90, LEVEL_MAX = 100 } vibro_level_t;

typedef enum { DURATION_SHORT = 400, DURATION_LONG = 600, DURATION_DEFAULT = DURATION_SHORT } vibro_duration_t;

typedef struct {
    vibro_event_t event;
    vibro_level_t level;
    vibro_duration_t duration;
} vibro_data_t;

typedef struct {
    char id[64]; // Уникальный ID (sbn.key из Android)
    char grp[32];
    char app[50];   // Имя приложения (Telegram)
    char title[64]; // Заголовок или имя отправителя
    char txt[160];  // Текст уведомления
    uint32_t ts;    // Время получения (Unix timestamp)
} notify_data;

typedef struct {
    char id[64]; // ID удаляемого уведомления
    char grp[32];
} notify_del_data;

typedef struct {
    uint32_t steps;
    float intensity;
} motion_step_data_t;

typedef struct {
    uint32_t total_steps;
    float rms;
    float threshold;
    float gyro_bias_y;
    int gesture_state;  // 0=IDLE, 1=CW, 2=CCW, 3=CONFIRM
} motion_debug_info_t;

typedef struct {
    char title[64];
    char artist[64];
    uint32_t position_sec;
    uint32_t duration_sec;
    bool is_playing;
} media_data_t;

typedef struct {
    int8_t signal_percent;   // -1 если неизвестно
    int8_t battery_percent;  // -1 если неизвестно
    bool charging;
    char carrier[16];        // имя оператора, может быть ""
} phone_status_data_t;

// ---------------------------------------------------------------------------
// Подписка с запоминанием instance-хендла. Экраны (app_nav) хранят такие
// записи у себя и в destroy() вызывают app_evt_unsubscribe() - это и есть
// "снять ВСЕ esp_event_handler_instance_unregister".
// ---------------------------------------------------------------------------
typedef struct {
    int32_t id;
    esp_event_handler_instance_t inst;   // NULL = не подписан
} app_evt_sub_t;

// Подписывает cb на (APP_EVENTS, id). Повторный вызов на уже активной записи
// возвращает ESP_ERR_INVALID_STATE (двойная подписка = утечка).
esp_err_t app_evt_subscribe(app_evt_sub_t *sub, int32_t id, esp_event_handler_t cb, void *arg);

// Идемпотентно: можно звать на неактивной/нулевой записи. Блокируется, пока
// выполняется уже запущенный обработчик, поэтому после возврата обработчик
// гарантированно не работает и больше не стартует.
void app_evt_unsubscribe(app_evt_sub_t *sub);

