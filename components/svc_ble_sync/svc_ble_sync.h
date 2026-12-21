#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

/**
 * @file svc_ble_sync.h
 * @brief Сервис Bluetooth Low Energy для синхронизации времени
 */

// Запуск BLE сервиса (оригинальная функция)
void svc_ble_sync_start(void);

// ★★★ НОВЫЕ: управление сервисом ★★★
bool svc_ble_sync_is_running(void);
void svc_ble_sync_advertise_stop(void);
void svc_ble_sync_advertise_start(void);
bool svc_ble_sync_is_advertising(void);

// Пустышка для совместимости с settings_tile (stop ничего не делает на самом деле)
void svc_ble_sync_stop(void);

void send_action_to_phone(uint8_t action_code);

// Сведения о связи для экрана «Система» (можно звать из любой задачи)
typedef struct {
    bool rssi_valid;
    int8_t rssi;
    uint16_t mtu;        // 0, если нет соединения
    int bonds;           // число сохранённых пар
    bool time_synced;    // телефон присылал время после включения
} svc_ble_link_info_t;
void svc_ble_get_link_info(svc_ble_link_info_t *out);
void svc_ble_delete_all_peers(void);

// Любая реальная активность обмена с телефоном: на ~4 с включает быстрый интервал
// соединения, затем автоматически возвращает экономичный (400-500 мс).
// Вызывайте перед отправкой телефону больших данных (телеметрия, шаги, логи).
void svc_ble_sync_activity(void);