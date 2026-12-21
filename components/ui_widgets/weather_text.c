#include "weather_text.h"

#include <stdio.h>
#include <string.h>

static const char *const COND_FULL[WEATHER_COND_MAX + 1] = {
    "Ясно", "Малооблачно", "Облачно", "Пасмурно", "Небольшой дождь", "Дождь",
    "Ливень", "Дождь со снегом", "Небольшой снег", "Снег", "Град", "Гроза",
};
static const char *const COND_SHORT[WEATHER_COND_MAX + 1] = {
    "Ясно", "Малообл.", "Облачно", "Пасмурно", "Н. дождь", "Дождь",
    "Ливень", "Дожд/снег", "Н. снег", "Снег", "Град", "Гроза",
};
static const char *const PREC_TYPE[5] = { "нет", "Дождь", "Дождь/снег", "Снег", "Град" };
static const char *const PART_NAME[4] = { "Ночь", "Утро", "День", "Вечер" };

const char *weather_cond_text(uint8_t cd)  { return COND_FULL[cd <= WEATHER_COND_MAX ? cd : WEATHER_COND_UNKNOWN]; }
const char *weather_cond_short(uint8_t cd) { return COND_SHORT[cd <= WEATHER_COND_MAX ? cd : WEATHER_COND_UNKNOWN]; }
const char *weather_prec_type_text(uint8_t pt) { return PREC_TYPE[pt <= 4 ? pt : 0]; }
const char *weather_part_name(uint8_t part) { return PART_NAME[part <= 3 ? part : 0]; }

bool weather_is_stale(const weather_report_t *r, time_t now_local)
{
    if (r == NULL || r->ts == 0) return false;
    return (int64_t)now_local - (int64_t)r->ts > WEATHER_STALE_SEC;
}

#define PUT(dst, ...) snprintf(dst, sizeof(dst), __VA_ARGS__)

void weather_format_now(const weather_report_t *r, time_t now_local, weather_now_view_t *o)
{
    memset(o, 0, sizeof(*o));
    const weather_now_t *n = &r->now;

    PUT(o->loc, "%s", r->loc);
    if (n->na & WEATHER_NA_TEMP) PUT(o->temp, "--");
    else                         PUT(o->temp, "%d", n->temp);
    PUT(o->cond, "%s", (n->na & WEATHER_NA_COND) ? "—" : weather_cond_text(n->cond));

    if (n->na & WEATHER_NA_FEELS) PUT(o->feels, "—");
    else                          PUT(o->feels, "%d°", n->feels);
    if (n->na & WEATHER_NA_WIND)  PUT(o->wind, "—");
    else                          PUT(o->wind, "%u.%u м/с", n->wind_x10 / 10, n->wind_x10 % 10);
    if (n->na & WEATHER_NA_PRESSURE) PUT(o->pressure, "—");
    else                             PUT(o->pressure, "%u мм", n->pressure_mm);
    if (n->na & WEATHER_NA_CLOUD) PUT(o->cloud, "—");
    else                          PUT(o->cloud, "%u%%", n->cloud_pct);

    if (n->na & WEATHER_NA_PREC)        PUT(o->precip, "—");
    else if (n->prec_type == 0)         PUT(o->precip, "нет");
    else if (n->na & WEATHER_NA_PROB)   PUT(o->precip, "%s", weather_prec_type_text(n->prec_type));
    else                                PUT(o->precip, "%s, %u%%", weather_prec_type_text(n->prec_type), n->prec_strength_pct);

    o->stale = weather_is_stale(r, now_local);
    if (r->ts == 0) {
        PUT(o->updated, "Обновлено —");
    } else {
        const unsigned hh = (r->ts / 3600) % 24, mm = (r->ts / 60) % 60;   // ts - секунды «локального» времени
        PUT(o->updated, o->stale ? "Обновлено %02u:%02u (устарело)" : "Обновлено %02u:%02u", hh, mm);
    }
}

void weather_format_part(const weather_part_t *p, weather_part_view_t *o)
{
    memset(o, 0, sizeof(*o));
    o->part = weather_part_name(p->part);
    o->cond = (p->na & WEATHER_NA_COND) ? "—" : weather_cond_short(p->cond);

    if (p->na & WEATHER_NA_TEMP)  PUT(o->temp, "—");  else PUT(o->temp, "%d°", p->temp);
    if (p->na & WEATHER_NA_FEELS) PUT(o->feels, "—"); else PUT(o->feels, "%d°", p->feels);

    if (p->na & WEATHER_NA_PREC)  PUT(o->prec_mm, "—");
    else if (p->prec_x10 == 0)    PUT(o->prec_mm, "0 мм");
    else                          PUT(o->prec_mm, "%u.%u мм", p->prec_x10 / 10, p->prec_x10 % 10);
    if (p->na & WEATHER_NA_PROB)  PUT(o->prec_pct, "—"); else PUT(o->prec_pct, "%u%%", p->prec_prob_pct);

    if (p->na & WEATHER_NA_WIND)  PUT(o->wind, "—");
    else                          PUT(o->wind, "%u м/с", (p->wind_x10 + 5) / 10);       // до целого
}
