#include "ble_advertise.h"
#include "ble_state.h"
#include "ble_power.h"
#include "esp_timer.h"

#include <string.h>

#include "esp_log.h"

static const char *TAG = "BLE_ADV";

// Если реклама не запустилась (стек ещё закрывает прошлое соединение, нехватка буферов), раньше часы
// молчали до перезагрузки BLE: телефон их не видел и не мог переподключиться. Теперь повторяем с
// нарастающей паузой (1 с ... 30 с). Таймер одноразовый и живёт только пока реклама не запущена.
#define ADV_RETRY_MIN_MS 1000
#define ADV_RETRY_MAX_MS 30000

static esp_timer_handle_t s_retry_timer = NULL;
static uint32_t s_retry_ms = ADV_RETRY_MIN_MS;
static bool s_retry_fast = true;

static bool adv_begin(bool fast);

static void adv_retry_cb(void *arg) {
    (void)arg;
    if (!ble_state.running || ble_state.advertising || ble_state.active_conn_handle != 0) return;
    ESP_LOGW(TAG, "Повторный запуск рекламы");
    if (adv_begin(s_retry_fast)) ble_power_adv_window_arm();
}

static void adv_retry_arm(bool fast) {
    if (s_retry_timer == NULL) {
        const esp_timer_create_args_t a = { .callback = adv_retry_cb, .name = "ble_adv_retry" };
        if (esp_timer_create(&a, &s_retry_timer) != ESP_OK) return;
    }
    s_retry_fast = fast;
    esp_timer_stop(s_retry_timer);
    esp_timer_start_once(s_retry_timer, (uint64_t)s_retry_ms * 1000ULL);
    s_retry_ms = s_retry_ms * 2 > ADV_RETRY_MAX_MS ? ADV_RETRY_MAX_MS : s_retry_ms * 2;
}

static void adv_retry_cancel(void) {
    if (s_retry_timer) esp_timer_stop(s_retry_timer);
    s_retry_ms = ADV_RETRY_MIN_MS;
}

static bool adv_begin(bool fast) {
    struct ble_gap_adv_params adv_params;
    struct ble_hs_adv_fields fields;
    int rc;

    memset(&fields, 0, sizeof(fields));

    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.tx_pwr_lvl_is_present = 1;
    fields.tx_pwr_lvl = 3;   // соответствует ESP_PWR_LVL_P3 в ble_config.c
    fields.name = (uint8_t *)"DharmaX";
    fields.name_len = strlen("DharmaX");
    fields.name_is_complete = 1;

    rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        ESP_LOGE(TAG, "adv_set_fields error: %d", rc);
        adv_retry_arm(fast);
        return false;
    }

    memset(&adv_params, 0, sizeof(adv_params));

    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;

    adv_params.itvl_min = fast ? BLE_ADV_FAST_MIN : BLE_ADV_SLOW_MIN;
    adv_params.itvl_max = fast ? BLE_ADV_FAST_MAX : BLE_ADV_SLOW_MAX;

    rc = ble_gap_adv_start(
        ble_state.own_addr_type,
        NULL,
        BLE_HS_FOREVER,
        &adv_params,
        ble_gap_event,
        NULL
    );

    if (rc == BLE_HS_EALREADY) {                 // уже рекламируемся - это не ошибка
        ble_state.advertising = true;
        adv_retry_cancel();
        return true;
    }
    if (rc != 0) {
        ESP_LOGE(TAG, "adv_start error: %d", rc);
        adv_retry_arm(fast);
        return false;
    }

    adv_retry_cancel();
    ble_state.advertising = true;
    ESP_LOGI(TAG, "Реклама запущена (%s)", fast ? "быстрая 60-80 мс" : "медленная 1.0-1.2 с");
    return true;
}

// Публичный старт: быстрая реклама, затем по таймеру - медленная.
void ble_advertise_start(void) {
    if (adv_begin(true)) ble_power_adv_window_arm();
}

// Вызывается таймером по окончании окна быстрой рекламы.
void ble_advertise_restart_slow(void) {
    if (ble_state.advertising) {
        if (ble_gap_adv_stop() != 0) return;
        ble_state.advertising = false;
    }
    adv_begin(false);
}

void ble_advertise_stop(void) {
    ble_power_adv_window_cancel();
    adv_retry_cancel();
    if (!ble_state.advertising)
        return;

    int rc = ble_gap_adv_stop();

    if (rc == 0) {
        ble_state.advertising = false;
        ESP_LOGI(TAG, "Реклама остановлена");
    } else {
        ESP_LOGE(TAG, "adv_stop error: %d", rc);
    }
}