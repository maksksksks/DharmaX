#include "svc_store.h"
#include "ble_gap_handler.h"
#include "ble_advertise.h"
#include "ble_logs.h"
#include "ble_state.h"
#include "ble_power.h"

#include <stdlib.h>
#include <string.h>

#include "app_events.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "esp_timer.h"
#include "svc_ble_sync.h"
#include "svc_vibro.h"

static const char *TAG = "BLE_GAP";

// ==========================================
// ACTION_WATCH_STORE_EMPTY (0x22)
// ==========================================
// Один раз за соединение, через ~1 с после подписки телефона на notify характеристики
// действий: если новостей и событий нет (часы после перезагрузки) - просим приложение
// прислать их заново. Одноразовый esp_timer живёт только между подпиской и срабатыванием
// (или отключением); периодических таймеров нет.
#define STORE_EMPTY_DELAY_MS 1000

static esp_timer_handle_t s_store_empty_timer = NULL;
static bool s_store_empty_sent = false;     // сброс при каждом новом соединении

static void store_empty_cb(void *arg) {
    (void)arg;
    if (ble_state.active_conn_handle == 0 || s_store_empty_sent) return;
    s_store_empty_sent = true;
    if (store_count_news() == 0 && store_count_events() == 0) {
        ESP_LOGI(TAG, "Хранилище пусто - запрос данных у приложения (0x22)");
        send_action_to_phone(ACTION_WATCH_STORE_EMPTY);
    }
}

static void store_empty_arm(void) {
    if (s_store_empty_sent) return;
    if (s_store_empty_timer == NULL) {
        const esp_timer_create_args_t a = { .callback = store_empty_cb, .name = "ble_store_empty" };
        if (esp_timer_create(&a, &s_store_empty_timer) != ESP_OK) return;
    }
    esp_timer_stop(s_store_empty_timer);    // повторная подписка перезапускает ожидание
    esp_timer_start_once(s_store_empty_timer, STORE_EMPTY_DELAY_MS * 1000ULL);
}

static void store_empty_reset(void) {
    if (s_store_empty_timer) esp_timer_stop(s_store_empty_timer);
    s_store_empty_sent = false;
}

// ==========================================
// CONNECT
// ==========================================

// ==========================================
// Инициация безопасности
// ==========================================
// Раньше часы запрашивали шифрование сразу при каждом подключении. Если телефон уже сопряжён, он сам
// начинает шифрование сохранённым ключом - два встречных запроса сталкивались, и соединение рвалось
// ("после отключения не подключаются обратно"). Теперь для известного пира ждём инициативы телефона
// SEC_WAIT_MS, и только если шифрования так и нет - запрашиваем сами. Новых пиров - сразу.
#define SEC_WAIT_MS 2500

static esp_timer_handle_t s_sec_timer = NULL;

static bool peer_has_bond(const struct ble_gap_conn_desc *desc) {
    struct ble_store_key_sec key;
    struct ble_store_value_sec val;
    memset(&key, 0, sizeof(key));
    key.peer_addr = desc->peer_id_addr;
    return ble_store_read_peer_sec(&key, &val) == 0 && val.ltk_present;
}

static void sec_timer_cb(void *arg) {
    (void)arg;
    const uint16_t h = ble_state.active_conn_handle;
    if (h == 0) return;
    struct ble_gap_conn_desc d;
    if (ble_gap_conn_find(h, &d) != 0 || d.sec_state.encrypted) return;
    ESP_LOGI(TAG, "Телефон не начал шифрование за %d мс - запрашиваем сами", SEC_WAIT_MS);
    int rc = ble_gap_security_initiate(h);
    if (rc != 0) ESP_LOGW(TAG, "security_initiate rc=%d", rc);
}

static void sec_defer_arm(void) {
    if (s_sec_timer == NULL) {
        const esp_timer_create_args_t a = { .callback = sec_timer_cb, .name = "ble_sec_wait" };
        if (esp_timer_create(&a, &s_sec_timer) != ESP_OK) return;
    }
    esp_timer_stop(s_sec_timer);
    esp_timer_start_once(s_sec_timer, SEC_WAIT_MS * 1000ULL);
}

// Ошибки шифрования, означающие "ключи сторон разошлись" (у телефона ключ есть, у нас нет, или наоборот)
static bool is_key_mismatch(int status) {
    return status == BLE_HS_HCI_ERR(BLE_ERR_PINKEY_MISSING) ||
           status == BLE_HS_HCI_ERR(BLE_ERR_CONN_TERM_MIC) ||
           status == BLE_HS_ENOENT;
}

static int s_key_mismatch_streak = 0;

static void on_connect(struct ble_gap_event *event) {
    const uint16_t conn_handle = event->connect.conn_handle;

    ESP_LOGI(TAG, "Телефон подключен! conn_handle=%d status=%d", conn_handle, event->connect.status);

    if (event->connect.status != 0) {
        ESP_LOGW(TAG, "Подключение не удалось (status=%d), перезапуск рекламы", event->connect.status);
        if (ble_state.running) ble_advertise_start();
        return;
    }

    ble_state.active_conn_handle = conn_handle;
    ble_state.advertising = false;
    store_empty_reset();

    int8_t rssi = 0;
    store_set_link(true);
    if (ble_gap_conn_rssi(conn_handle, &rssi) == 0) {
        ESP_LOGI(TAG, "📶 RSSI телефона при подключении: %d dBm", rssi);
        store_set_rssi(rssi);
    }

    // ★ POWER: сопряжение и первый обмен - в быстром профиле, затем автоматически IDLE (400-500 мс)
    ble_power_on_connect(conn_handle);

    if (!ble_state.bonds_loaded) {
        ESP_LOGW(TAG, "⚠ Подключение до загрузки ключей, ждём 100мс...");
        vTaskDelay(pdMS_TO_TICKS(100));
    }

    struct ble_gap_conn_desc desc;
    if (ble_gap_conn_find(conn_handle, &desc) == 0) {
        if (desc.sec_state.encrypted) {
            ESP_LOGI(TAG, "✓ Соединение уже зашифровано (bond восстановлен из NVS)");
        } else if (peer_has_bond(&desc)) {
            ESP_LOGI(TAG, "Пир сопряжён: ждём, пока телефон сам включит шифрование");
            sec_defer_arm();
        } else {
            ESP_LOGI(TAG, "⏳ Новый пир. Инициируем запрос на сопряжение...");
            int rc_sec = ble_gap_security_initiate(conn_handle);
            if (rc_sec != 0) {
                ESP_LOGE(TAG, "Ошибка инициации безопасности: %d", rc_sec);
            }
        }
    }

    svc_vibro_send_event(VIBRATION_EVENT_SINGLE_SHORT, LEVEL_MAX, DURATION_DEFAULT);
}

// ==========================================
// DISCONNECT
// ==========================================

static void on_disconnect(struct ble_gap_event *event) {
    // Причина обязательна в логе: 0x08 таймаут, 0x13 телефон сам, 0x3D ошибка шифрования (ключи разошлись)
    ESP_LOGI(TAG, "Телефон отключен. reason=0x%02X", event->disconnect.reason & 0xFF);
    if (s_sec_timer) esp_timer_stop(s_sec_timer);
    ble_state.active_conn_handle = 0;
    ble_state.log_subscribed = false;
    store_empty_reset();
    store_set_link(false);          // заодно сбрасывает RSSI
    ble_power_on_disconnect();

    esp_event_post(APP_EVENTS, EVT_BLE_CLOSE_PIN, NULL, 0, pdMS_TO_TICKS(100));
    svc_vibro_send_event(VIBRATION_EVENT_DOUBLE_LONG, LEVEL_HIGH, DURATION_DEFAULT);

    if (ble_state.running) ble_advertise_start();
}

// ==========================================
// ENC_CHANGE
// ==========================================

static void on_enc_change(struct ble_gap_event *event) {
    ble_power_activity();
    if (event->enc_change.status == 0) {
        s_key_mismatch_streak = 0;
        ESP_LOGI(TAG, "✓ Шифрование установлено успешно");
        esp_event_post(APP_EVENTS, EVT_BLE_CLOSE_PIN, NULL, 0, pdMS_TO_TICKS(100));
        svc_vibro_send_event(VIBRATION_EVENT_SINGLE_SHORT, LEVEL_MAX, DURATION_DEFAULT);
    } else {
        const int status = event->enc_change.status;
        if (!is_key_mismatch(status)) {
            ESP_LOGE(TAG, "✗ Ошибка шифрования: 0x%04X (%d) — bond не трогаем (не похоже на расхождение ключей)", status, status);
            return;
        }
        // Ключи разошлись. Одиночный сбой может быть случайным и портить хороший bond нельзя, поэтому стираем
        // ключ этого пира только при ВТОРОМ подряд таком сбое: тогда телефон при следующем подключении
        // сопрягается заново (PIN вводится один раз), без ручного "забыть устройство".
        s_key_mismatch_streak++;
        ESP_LOGE(TAG, "✗ Ключи не совпадают: 0x%04X, подряд: %d", status, s_key_mismatch_streak);
        if (s_key_mismatch_streak >= 2) {
            struct ble_gap_conn_desc d;
            if (ble_gap_conn_find(event->enc_change.conn_handle, &d) == 0) {
                ESP_LOGW(TAG, "Стираем устаревший ключ пира и разрываем связь: следующее подключение - новое сопряжение");
                ble_store_util_delete_peer(&d.peer_id_addr);
            }
            s_key_mismatch_streak = 0;
            ble_gap_terminate(event->enc_change.conn_handle, BLE_ERR_REM_USER_CONN_TERM);
        }
    }
}

// ==========================================
// SUBSCRIBE
// ==========================================

static void on_subscribe(struct ble_gap_event *event) {
    ESP_LOGI(TAG, "📡 SUBSCRIBE: attr_handle=0x%04X, cur_notify=%d, cur_indicate=%d",
             event->subscribe.attr_handle,
             event->subscribe.cur_notify,
             event->subscribe.cur_indicate);

    // attr_handle в событии — это handle значения характеристики
    if (event->subscribe.attr_handle == ble_state.action_chr_val_handle) {
        if (event->subscribe.cur_notify != 0) store_empty_arm();
        return;
    }
    if (event->subscribe.attr_handle != ble_state.log_chr_val_handle) return;

    ble_state.log_subscribed = (event->subscribe.cur_notify != 0);
    if (ble_state.log_subscribed) ble_power_activity();   // поток логов идёт в быстром профиле
    ESP_LOGI(TAG, "📡 Log subscription: %s", ble_state.log_subscribed ? "✅ ENABLED" : "❌ DISABLED");

    if (!ble_state.log_subscribed && ble_state.log_queue != NULL) {
        ble_log_item_t *item;
        int count = 0;
        while (xQueueReceive(ble_state.log_queue, &item, 0) == pdTRUE) {
            if (item) free(item);
            count++;
        }
        ESP_LOGI(TAG, "   🗑️ Очищено %d элементов из очереди", count);
    }
}

// ==========================================
// PASSKEY
// ==========================================

static void on_passkey(struct ble_gap_event *event) {
    ESP_LOGI(TAG, "PASSKEY_ACTION event");
    ble_power_activity();   // ввод PIN: держим быстрый профиль, чтобы обмен SMP не тормозил

    if (event->passkey.params.action != BLE_SM_IOACT_DISP) return;

    svc_vibro_send_event(VIBRATION_EVENT_DOUBLE_SHORT, LEVEL_MAX, DURATION_DEFAULT);

    // Случайный 6-значный PIN с ведущими нулями
    uint32_t passkey_val = esp_random() % 1000000;
    char pin_str[7];
    snprintf(pin_str, sizeof(pin_str), "%06lu", (unsigned long)passkey_val);
    ESP_LOGI(TAG, ">>> ВВЕДИТЕ PIN НА ТЕЛЕФОНЕ: %s <<<", pin_str);

    ble_pin_event_data_t evt_data;
    strncpy(evt_data.pin, pin_str, sizeof(evt_data.pin));
    evt_data.pin[sizeof(evt_data.pin) - 1] = '\0';

    esp_err_t err = esp_event_post(APP_EVENTS, EVT_BLE_SHOW_PIN, &evt_data, sizeof(evt_data), pdMS_TO_TICKS(100));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to post PIN event: %s", esp_err_to_name(err));
    }

    struct ble_sm_io pkey = {0};
    pkey.action = BLE_SM_IOACT_DISP;
    pkey.passkey = passkey_val;
    int rc = ble_sm_inject_io(event->passkey.conn_handle, &pkey);
    if (rc != 0) {
        ESP_LOGE(TAG, "ble_sm_inject_io failed: %d", rc);
    }
}

// ==========================================
// REPEAT_PAIRING
// ==========================================

static int on_repeat_pairing(struct ble_gap_event *event) {
    struct ble_gap_conn_desc desc;
    int rc = ble_gap_conn_find(event->repeat_pairing.conn_handle, &desc);
    if (rc == 0) {
        ESP_LOGW(TAG, "🔄 REPEAT_PAIRING: телефон пересопрягается. Удаляем старый ключ и разрешаем новое сопряжение.");
        ble_store_util_delete_peer(&desc.peer_id_addr);
    } else {
        ESP_LOGW(TAG, "🔄 REPEAT_PAIRING (desc lookup rc=%d) — разрешаем новое сопряжение", rc);
    }
    return BLE_GAP_REPEAT_PAIRING_RETRY; // не IGNORE!
}

// ==========================================
// Диспетчер
// ==========================================

int ble_gap_event(struct ble_gap_event *event, void *arg) {
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:        on_connect(event);      break;
    case BLE_GAP_EVENT_DISCONNECT:     on_disconnect(event);   break;
    case BLE_GAP_EVENT_ENC_CHANGE:     on_enc_change(event);   break;
    case BLE_GAP_EVENT_SUBSCRIBE:      on_subscribe(event);    break;
    case BLE_GAP_EVENT_CONN_UPDATE:    ble_power_on_conn_update(event->conn_update.conn_handle); break;
    case BLE_GAP_EVENT_PASSKEY_ACTION: on_passkey(event);      break;
    case BLE_GAP_EVENT_REPEAT_PAIRING: return on_repeat_pairing(event);
    default: break;
    }
    return 0;
}