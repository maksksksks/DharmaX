// Хостовый тест svc_store (ТЗ п. 2.1): погодный отчёт, дедупликация, события.
#include <string.h>
#include "test_common.h"
#include "svc_store.h"

static void reset(void) { host_evt_count = 0; }

static weather_report_t sample(void)
{
    weather_report_t r;
    memset(&r, 0, sizeof(r));
    strcpy(r.loc, "Москва, Россия");
    r.ts = 1700000000;
    r.now.valid = true;
    r.now.temp = -3; r.now.feels = -8; r.now.wind_x10 = 44; r.now.pressure_mm = 752;
    r.now.cloud_pct = 75; r.now.cond = 9; r.now.prec_type = 3; r.now.prec_strength_pct = 50;
    r.parts_count = 2;
    r.parts[0] = (weather_part_t){ .part = 0, .temp = -5, .feels = -9, .wind_x10 = 35, .pressure_mm = 750,
                                   .prec_x10 = 4, .cloud_pct = 50, .cond = 2, .prec_prob_pct = 30 };
    r.parts[1] = (weather_part_t){ .part = 1, .temp = -2, .feels = -6, .wind_x10 = 30, .pressure_mm = 751 };
    return r;
}

static void test_weather(void)
{
    weather_report_t out;
    CHECK(!store_get_weather_report(&out));            // данных ещё нет
    CHECK(sizeof(weather_report_t) <= 128);

    weather_report_t r = sample();
    reset();
    store_set_weather_report(&r);
    CHECK(host_evt_count_id(EVT_STORE_WEATHER_UPDATED) == 1);
    CHECK(host_evts[0].size == sizeof(weather_report_t));   // событие несёт копию отчёта

    CHECK(store_get_weather_report(&out));
    CHECK(strcmp(out.loc, "Москва, Россия") == 0);
    CHECK(out.now.temp == -3 && out.now.wind_x10 == 44 && out.parts_count == 2);
    CHECK(out.parts[1].temp == -2);

    // Тот же отчёт ещё раз - события нет (дедуп)
    reset();
    store_set_weather_report(&r);
    CHECK(host_evt_count == 0);

    // «Грязные» байты выравнивания и мусор за терминатором строки не должны давать ложное событие
    weather_report_t dirty;
    memset(&dirty, 0xFF, sizeof(dirty));
    dirty = r;                                          // копирует и "мусор" выравнивания из r
    memset(dirty.loc + strlen(dirty.loc) + 1, 0x7F, 8); // мусор после '\0'
    dirty.parts[3].temp = 99;                           // неиспользуемый элемент (parts_count = 2)
    store_set_weather_report(&dirty);
    CHECK(host_evt_count == 0);

    // Реальное изменение - событие
    r.now.temp = -4;
    store_set_weather_report(&r);
    CHECK(host_evt_count_id(EVT_STORE_WEATHER_UPDATED) == 1);

    // Изменение значимого элемента прогноза - событие
    reset();
    r.parts[1].temp = 0;
    store_set_weather_report(&r);
    CHECK(host_evt_count_id(EVT_STORE_WEATHER_UPDATED) == 1);

    // parts_count > 4 зажимается, строка без терминатора не выходит за буфер
    reset();
    weather_report_t bad;
    memset(&bad, 'x', sizeof(bad));
    bad.parts_count = 200;
    store_set_weather_report(&bad);
    CHECK(store_get_weather_report(&out));
    CHECK(out.parts_count == STORE_WEATHER_PARTS);
    CHECK(strlen(out.loc) == sizeof(out.loc) - 1);

    store_set_weather_report(NULL);                     // не падает
    CHECK(!store_get_weather_report(NULL));
}

// ТЗ п. 3.10: запись с тем же id заменяется, а не дублируется (экран видит одну карточку)
static void test_feed_dedup(void)
{
    notify_data n;
    for (int i = 0; i < 3; i++) {
        memset(&n, 0, sizeof(n));
        strcpy(n.id, "same-id");
        strcpy(n.title, "Заголовок");
        snprintf(n.txt, sizeof(n.txt), "версия %d", i);
        n.ts = 100 + i;
        store_put_notification(&n);
        store_put_event(&n);
        store_put_news(&n);
    }
    CHECK(store_count_notifications() == 1);
    CHECK(store_count_events() == 1);
    CHECK(store_count_news() == 1);

    notify_data out[4];
    CHECK(store_get_notifications(out, 4) == 1);
    CHECK(strcmp(out[0].txt, "версия 2") == 0);             // осталась самая свежая версия

    // Другой id - вторая запись; повтор первого id снова схлопывается и становится самым новым
    memset(&n, 0, sizeof(n));
    strcpy(n.id, "other");
    store_put_notification(&n);
    CHECK(store_count_notifications() == 2);
    memset(&n, 0, sizeof(n));
    strcpy(n.id, "same-id");
    strcpy(n.txt, "версия 3");
    store_put_notification(&n);
    CHECK(store_count_notifications() == 2);
    CHECK(store_get_notifications(out, 4) == 2);
    CHECK(strcmp(out[1].id, "same-id") == 0 && strcmp(out[1].txt, "версия 3") == 0);
}

int main(void)
{
    svc_store_init();
    test_weather();
    test_feed_dedup();
    TEST_DONE();
}
