#include <string.h>
#include <stdlib.h>
#include "esp_event.h"
#include "esp_log.h"
#include "svc_vibro.h"

ESP_EVENT_DECLARE_BASE(APP_EVENTS);
esp_event_base_t APP_EVENTS = "APP_EVENTS";

int host_verbose = 0;
host_evt_t host_evts[HOST_EVT_MAX];
int host_evt_count = 0;
int host_vibro_calls = 0;

esp_err_t esp_event_post(esp_event_base_t base, int32_t id, void *data, size_t size, TickType_t ticks)
{
    (void)base; (void)ticks;
    if (host_evt_count < HOST_EVT_MAX) {
        host_evt_t *e = &host_evts[host_evt_count++];
        e->id = id;
        e->size = size < HOST_EVT_DATA_MAX ? size : HOST_EVT_DATA_MAX;
        if (data && e->size) memcpy(e->data, data, e->size);
    }
    return ESP_OK;
}

int host_evt_count_id(int32_t id)
{
    int n = 0;
    for (int i = 0; i < host_evt_count; i++) if (host_evts[i].id == id) n++;
    return n;
}

void svc_vibro_send_event(vibro_event_t event, vibro_level_t level, vibro_duration_t duration)
{
    (void)event; (void)level; (void)duration;
    host_vibro_calls++;
}

__attribute__((constructor)) static void host_init(void) { host_verbose = getenv("HOST_VERBOSE") != NULL; }
