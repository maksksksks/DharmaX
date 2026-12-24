#pragma once
#include "app_events.h"
void svc_vibro_send_event(vibro_event_t event, vibro_level_t level, vibro_duration_t duration);
extern int host_vibro_calls;              // сколько раз часы «завибрировали»
