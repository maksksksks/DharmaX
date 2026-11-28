#include "svc_config.h"
#include "ble_config.h"

#include "esp_bt.h"
#include "esp_log.h"
#include "host/ble_hs.h"

static const char *TAG = "BLE_CFG";

void ble_config_security(void) {
    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_DISP_ONLY; // есть экран, нет ввода
    ble_hs_cfg.sm_bonding = 1;                      // запоминаем устройства
    ble_hs_cfg.sm_mitm = 1;                         // MITM-защита (PIN)
    ble_hs_cfg.sm_sc = 1;                           // LE Secure Connections

    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;

    ESP_LOGI(TAG, "✓ Настроен обмен ключами: ENC+ID (поддержка RPA)");
}

// Уровни ESP_PWR_LVL_* идут с шагом 3 дБ: N12=0, N9=1, N6=2, N3=3, N0=4, P3=5, P6=6, P9=7.
// Значение берётся из svc_config (дБм) и применяется при старте BLE.
void ble_config_tx_power(void) {
    int dbm = svc_config_get_i8(CFG_BLE_TX_POWER);
    esp_power_level_t lvl = (esp_power_level_t)((dbm + 12 + 1) / 3);   // округление к ближайшему уровню
    if (lvl > ESP_PWR_LVL_P9) lvl = ESP_PWR_LVL_P9;

    esp_err_t err = esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_DEFAULT, lvl);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "✅ BLE TX Power set to %+d dBm (level %d)", ((int)lvl * 3) - 12, (int)lvl);
    } else {
        ESP_LOGW(TAG, "⚠ Failed to set TX Power: %s", esp_err_to_name(err));
    }
    esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_ADV, lvl);
    esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_CONN_HDL0, lvl);
}