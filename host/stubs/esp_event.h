#pragma once
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
typedef const char *esp_event_base_t;
typedef void *esp_event_handler_instance_t;
typedef void (*esp_event_handler_t)(void *arg, esp_event_base_t base, int32_t id, void *data);
#define ESP_EVENT_DECLARE_BASE(b) extern esp_event_base_t b
esp_err_t esp_event_post(esp_event_base_t base, int32_t id, void *data, size_t size, TickType_t ticks);

// --- хуки теста: журнал опубликованных событий ---
#define HOST_EVT_MAX 64
#define HOST_EVT_DATA_MAX 512
typedef struct { int32_t id; size_t size; unsigned char data[HOST_EVT_DATA_MAX]; } host_evt_t;
extern host_evt_t host_evts[HOST_EVT_MAX];
extern int host_evt_count;
int host_evt_count_id(int32_t id);        // сколько раз опубликовано событие id
