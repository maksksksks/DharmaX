#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @file svc_config.h
 * @brief Типизированные настройки поверх NVS.
 *
 * Модель:
 *  - Все значения лежат в RAM (int32_t на ключ); чтение - обычное обращение к
 *    памяти: без мьютекса, без NVS. До svc_config_init() возвращаются значения по умолчанию.
 *  - Запись: значение зажимается в [min, max], кладётся в RAM и, если оно
 *    изменилось, публикуется EVT_CONFIG_CHANGED. В NVS оно уходит отложенно
 *    (SVC_CONFIG_FLUSH_DELAY_MS после последнего изменения одним коммитом):
 *    ползунок яркости не изнашивает флеш. Периодических таймеров нет - one-shot
 *    esp_timer живёт только пока есть несохранённые изменения.
 *  - svc_config_flush() - немедленно (перед выключением/глубоким сном).
 *
 * Новый ключ - одна строка в CONFIG_KEYS: X(имя, ТИП, min, max, по_умолчанию).
 * Имя ключа в NVS = имя без "CFG_" (в пределах 15 символов, проверяется при сборке).
 */

typedef enum { CFG_AOD_OFF = 0, CFG_AOD_ON = 1 } cfg_aod_mode_t;

//          имя                  тип  min  max  default
#define CONFIG_KEYS(X) \
    X(CFG_AOD_MODE,        U8,    0,   1,   CFG_AOD_ON) \
    X(CFG_AOD_BRIGHTNESS,  U8,    1,   100, 20)         \
    X(CFG_SCREEN_SLEEP,    U8,    0,   1,   1)          \
    X(CFG_SCREEN_TIMEOUT,  U16,   5,   300, 20)         \
    X(CFG_AUTO_BRIGHTNESS, U8,    0,   1,   1)          \
    X(CFG_BLE_TX_POWER,    I8,   -12,  9,   3)          \
    X(CFG_USB_MODE,        U8,    0,   2,   0)

typedef enum {
#define X(id, type, mn, mx, def) id,
    CONFIG_KEYS(X)
#undef X
    CFG__COUNT
} cfg_key_t;

typedef struct {
    int32_t key;     // cfg_key_t
    int32_t value;
} svc_config_changed_t;

#define SVC_CONFIG_FLUSH_DELAY_MS 1500

/** Загружает значения из NVS (nvs_flash_init() уже вызван) и создаёт отложенный flush. Идемпотентна. */
esp_err_t svc_config_init(void);

/** Записать в NVS всё несохранённое прямо сейчас. */
esp_err_t svc_config_flush(void);

/** Вернуть ключ к значению по умолчанию (публикует событие, если значение менялось). */
void svc_config_reset(cfg_key_t key);

// Типизированный доступ. Несовпадение типа ключа и функции пишется в лог (значение всё равно корректно).
uint8_t  svc_config_get_u8(cfg_key_t key);
uint16_t svc_config_get_u16(cfg_key_t key);
int8_t   svc_config_get_i8(cfg_key_t key);
bool     svc_config_get_bool(cfg_key_t key);

void svc_config_set_u8(cfg_key_t key, uint8_t v);
void svc_config_set_u16(cfg_key_t key, uint16_t v);
void svc_config_set_i8(cfg_key_t key, int8_t v);
void svc_config_set_bool(cfg_key_t key, bool v);

#ifdef __cplusplus
}
#endif
