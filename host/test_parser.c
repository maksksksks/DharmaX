// Хостовый тест парсера пакетов от приложения (ТЗ п. 1.2): настоящий ble_notify_parser.c
// и настоящий svc_store.c, заглушки IDF - в stubs/.
#include <string.h>
#include "test_common.h"
#include "app_events.h"
#include "ble_notify_parser.h"
#include "svc_store.h"
#include "svc_vibro.h"

static void reset(void) { host_evt_count = 0; host_vibro_calls = 0; }

static void test_n_new_vibrates(void)
{
    reset();
    ble_notify_parse_json("{\"t\":\"n_new\",\"d\":{\"id\":\"n1\",\"app\":\"Telegram\",\"title\":\"Аня\",\"txt\":\"Привет\",\"ts\":100}}");
    CHECK(host_vibro_calls == 1);                       // уведомления вибрируют, как раньше
    CHECK(store_count_notifications() == 1);
    CHECK(host_evt_count_id(EVT_STORE_NOTIFICATION_ADDED) == 1);
}

static void test_e_new_sil(void)
{
    reset();
    ble_notify_parse_json("{\"t\":\"e_new\",\"d\":{\"id\":\"e1\",\"title\":\"Встреча\",\"ts\":200}}");
    CHECK(host_vibro_calls == 1);                       // без sil - вибрация

    reset();
    ble_notify_parse_json("{\"t\":\"e_new\",\"d\":{\"id\":\"e2\",\"title\":\"Тихое\",\"ts\":201,\"sil\":1}}");
    CHECK(host_vibro_calls == 0);                       // sil:1 - тихо
    CHECK(host_evt_count_id(EVT_STORE_EVENT_ADDED) == 1);   // но событие в хранилище попало

    reset();
    ble_notify_parse_json("{\"t\":\"e_new\",\"d\":{\"id\":\"e3\",\"title\":\"Тихое bool\",\"ts\":202,\"sil\":true}}");
    CHECK(host_vibro_calls == 0);

    reset();
    ble_notify_parse_json("{\"t\":\"e_new\",\"d\":{\"id\":\"e4\",\"title\":\"Не тихое\",\"ts\":203,\"sil\":0}}");
    CHECK(host_vibro_calls == 1);                       // sil:0 - вибрирует
    CHECK(store_count_events() == 4);
}

static void test_news_never_vibrate(void)
{
    reset();
    for (int i = 0; i < 5; i++) {
        char json[200];
        snprintf(json, sizeof(json), "{\"t\":\"news_new\",\"d\":{\"id\":\"w%d\",\"title\":\"Новость %d\",\"ts\":300,\"sil\":0}}", i, i);
        ble_notify_parse_json(json);
    }
    CHECK(host_vibro_calls == 0);                       // поток новостей не вибрирует
    CHECK(store_count_news() == 5);
}

static void test_garbage(void)
{
    reset();
    ble_notify_parse_json("не json");
    ble_notify_parse_json("{\"t\":\"unknown\",\"d\":{}}");
    ble_notify_parse_json("{\"t\":\"n_new\"}");         // нет d
    ble_notify_parse_json("{}");
    CHECK(host_vibro_calls == 0);
    CHECK(host_evt_count == 0);
}


static weather_report_t get_report(void)
{
    weather_report_t r;
    memset(&r, 0, sizeof(r));
    store_get_weather_report(&r);
    return r;
}

static void test_weather_full(void)
{
    reset();
    ble_notify_parse_json(
        "{\"t\":\"weather\",\"d\":{"
        "\"loc\":\"Москва, Россия\",\"ts\":1700000000,"
        "\"c\":{\"t\":-3,\"f\":-8,\"w\":4.4,\"p\":752,\"cl\":75,\"cd\":9,\"pt\":3,\"ps\":50},"
        "\"f\":["
        "{\"n\":0,\"t\":-5,\"f\":-9,\"w\":3.5,\"p\":750,\"cl\":50,\"cd\":0,\"m\":0.4,\"r\":30},"
        "{\"n\":1,\"t\":-2,\"f\":-6,\"w\":3.0,\"p\":751,\"cl\":20,\"cd\":1,\"m\":0,\"r\":0},"
        "{\"n\":2,\"t\":1,\"f\":-3,\"w\":5.5,\"p\":752,\"cl\":90,\"cd\":5,\"m\":12.5,\"r\":80},"
        "{\"n\":3,\"t\":-1,\"f\":-5,\"w\":2.2,\"p\":753,\"cl\":100,\"cd\":11,\"m\":0.1,\"r\":10}]}}");
    CHECK(host_vibro_calls == 0);                          // погода не вибрирует
    CHECK(host_evt_count_id(EVT_STORE_WEATHER_UPDATED) == 1);

    weather_report_t r = get_report();
    CHECK(strcmp(r.loc, "Москва, Россия") == 0);           // кириллица в loc
    CHECK(r.ts == 1700000000u);
    CHECK(r.now.valid && r.now.na == 0);
    CHECK(r.now.temp == -3 && r.now.feels == -8);
    CHECK(r.now.wind_x10 == 44 && r.now.pressure_mm == 752);
    CHECK(r.now.cloud_pct == 75 && r.now.cond == 9);
    CHECK(r.now.prec_type == 3 && r.now.prec_strength_pct == 50);
    CHECK(r.parts_count == 4);
    CHECK(r.parts[0].part == 0 && r.parts[0].temp == -5 && r.parts[0].feels == -9);
    CHECK(r.parts[0].wind_x10 == 35 && r.parts[0].prec_x10 == 4 && r.parts[0].prec_prob_pct == 30);
    CHECK(r.parts[2].prec_x10 == 125 && r.parts[2].cond == 5);
    CHECK(r.parts[3].part == 3 && r.parts[3].cond == 11);
    CHECK(r.parts[0].na == 0 && r.parts[3].na == 0);

    // Тот же пакет повторно - события нет
    reset();
    ble_notify_parse_json(
        "{\"t\":\"weather\",\"d\":{"
        "\"loc\":\"Москва, Россия\",\"ts\":1700000000,"
        "\"c\":{\"t\":-3,\"f\":-8,\"w\":4.4,\"p\":752,\"cl\":75,\"cd\":9,\"pt\":3,\"ps\":50},"
        "\"f\":["
        "{\"n\":0,\"t\":-5,\"f\":-9,\"w\":3.5,\"p\":750,\"cl\":50,\"cd\":0,\"m\":0.4,\"r\":30},"
        "{\"n\":1,\"t\":-2,\"f\":-6,\"w\":3.0,\"p\":751,\"cl\":20,\"cd\":1,\"m\":0,\"r\":0},"
        "{\"n\":2,\"t\":1,\"f\":-3,\"w\":5.5,\"p\":752,\"cl\":90,\"cd\":5,\"m\":12.5,\"r\":80},"
        "{\"n\":3,\"t\":-1,\"f\":-5,\"w\":2.2,\"p\":753,\"cl\":100,\"cd\":11,\"m\":0.1,\"r\":10}]}}");
    CHECK(host_evt_count == 0);
}

static void test_weather_clamp_and_missing(void)
{
    // Выход за диапазоны зажимается, неизвестный cd -> 3, лишние элементы f отбрасываются
    reset();
    ble_notify_parse_json(
        "{\"t\":\"weather\",\"d\":{\"loc\":\"X\",\"ts\":5,"
        "\"c\":{\"t\":-120,\"f\":99,\"w\":80.0,\"p\":100,\"cl\":150,\"cd\":42,\"pt\":9,\"ps\":-5},"
        "\"f\":[{\"n\":7,\"t\":1,\"cd\":-1,\"m\":900,\"r\":101},{},{},{},{\"n\":2}]}}");
    weather_report_t r = get_report();
    CHECK(r.now.temp == -90 && r.now.feels == 60);
    CHECK(r.now.wind_x10 == 600 && r.now.pressure_mm == 500);
    CHECK(r.now.cloud_pct == 100 && r.now.cond == WEATHER_COND_UNKNOWN);
    CHECK(r.now.prec_type == 4 && r.now.prec_strength_pct == 0);
    CHECK(r.parts_count == STORE_WEATHER_PARTS);           // пятый элемент отброшен
    CHECK(r.parts[0].part == 3);                           // n=7 -> зажато до 3
    CHECK(r.parts[0].cond == WEATHER_COND_UNKNOWN);
    CHECK(r.parts[0].prec_x10 == 5000 && r.parts[0].prec_prob_pct == 100);

    // Отсутствующие поля: 0 + бит NA («—» на экране)
    reset();
    ble_notify_parse_json("{\"t\":\"weather\",\"d\":{\"loc\":\"Y\",\"c\":{\"t\":0,\"cd\":2}}}");
    r = get_report();
    CHECK(r.now.valid && r.now.temp == 0 && !(r.now.na & WEATHER_NA_TEMP));   // 0 °C - реальное значение
    CHECK(r.now.na & WEATHER_NA_FEELS);
    CHECK(r.now.na & WEATHER_NA_WIND);
    CHECK(r.now.na & WEATHER_NA_PRESSURE);
    CHECK(r.now.na & WEATHER_NA_CLOUD);
    CHECK(!(r.now.na & WEATHER_NA_COND) && r.now.cond == 2);
    CHECK(r.now.na & WEATHER_NA_PREC);
    CHECK(r.ts == 0 && r.parts_count == 0);                // нет f - нет частей

    // Только прогноз, две части
    reset();
    ble_notify_parse_json("{\"t\":\"weather\",\"d\":{\"loc\":\"Z\",\"f\":[{\"n\":1,\"t\":4},{\"n\":2,\"t\":6}]}}");
    r = get_report();
    CHECK(!r.now.valid && r.parts_count == 2 && r.parts[1].temp == 6);
    CHECK(r.parts[0].na & WEATHER_NA_COND);

    // Пакет без c и f игнорируется
    reset();
    ble_notify_parse_json("{\"t\":\"weather\",\"d\":{\"loc\":\"Q\"}}");
    CHECK(host_evt_count == 0);
    CHECK(host_vibro_calls == 0);
}

static void test_weather_loc_utf8(void)
{
    // 24 кириллических буквы = 48 байт > 40: усечение по границе символа, без обрывка
    reset();
    ble_notify_parse_json("{\"t\":\"weather\",\"d\":{\"loc\":\"АБВГДЕЖЗИЙКЛМНОПРСТУФХЦЧШ\",\"c\":{\"t\":1}}}");
    weather_report_t r = get_report();
    size_t n = strlen(r.loc);
    CHECK(n <= 40);
    CHECK(n % 2 == 0);                                     // кириллица - по 2 байта: нечётная длина = разрезанная буква
    CHECK(strncmp(r.loc, "АБВГДЕЖЗИЙКЛМНОПРСТУФ", 40) == 0);
}

int main(void)
{
    svc_store_init();
    test_n_new_vibrates();
    test_e_new_sil();
    test_news_never_vibrate();
    test_garbage();
    test_weather_full();
    test_weather_clamp_and_missing();
    test_weather_loc_utf8();
    TEST_DONE();
}
