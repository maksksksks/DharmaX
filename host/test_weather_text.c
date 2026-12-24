// Хостовый тест текстов погоды (ТЗ п. 4.2, 4.3): чистый weather_text.c
#include <string.h>
#include "test_common.h"
#include "weather_text.h"

int main(void)
{
    // Таблицы условий
    CHECK(strcmp(weather_cond_text(0), "Ясно") == 0 && strcmp(weather_cond_text(11), "Гроза") == 0);
    CHECK(strcmp(weather_cond_text(7), "Дождь со снегом") == 0);
    CHECK(strcmp(weather_cond_text(12), "Пасмурно") == 0 && strcmp(weather_cond_text(255), "Пасмурно") == 0);   // неизвестный -> 3
    for (int c = 0; c <= 11; c++) {
        CHECK(strlen(weather_cond_short(c)) <= 18);     // до 9 символов кириллицей (2 байта каждый)
        CHECK(strlen(weather_cond_text(c)) > 0);
    }
    CHECK(strcmp(weather_prec_type_text(0), "нет") == 0 && strcmp(weather_prec_type_text(4), "Град") == 0);
    CHECK(strcmp(weather_part_name(0), "Ночь") == 0 && strcmp(weather_part_name(3), "Вечер") == 0);

    // Экран 1 по пакету из ТЗ
    weather_report_t r;
    memset(&r, 0, sizeof(r));
    strcpy(r.loc, "Москва, Россия");
    r.ts = 1700000000;                                   // 22:13:20
    r.now = (weather_now_t){ .temp = -3, .feels = -8, .wind_x10 = 44, .pressure_mm = 752, .cloud_pct = 75,
                             .cond = 9, .prec_type = 3, .prec_strength_pct = 50, .valid = true };
    weather_now_view_t v;
    weather_format_now(&r, 1700000000 + 600, &v);
    CHECK(strcmp(v.temp, "-3") == 0 && strcmp(v.feels, "-8°") == 0);
    CHECK(strcmp(v.wind, "4.4 м/с") == 0 && strcmp(v.pressure, "752 мм") == 0 && strcmp(v.cloud, "75%") == 0);
    CHECK(strcmp(v.precip, "Снег, 50%") == 0 && strcmp(v.cond, "Снег") == 0);
    CHECK(strcmp(v.updated, "Обновлено 22:13") == 0 && !v.stale);

    r.now.prec_type = 1; weather_format_now(&r, 1700000000, &v); CHECK(strcmp(v.precip, "Дождь, 50%") == 0);
    r.now.prec_type = 4; r.now.prec_strength_pct = 30; weather_format_now(&r, 1700000000, &v); CHECK(strcmp(v.precip, "Град, 30%") == 0);
    r.now.prec_type = 2; weather_format_now(&r, 1700000000, &v); CHECK(strcmp(v.precip, "Дождь/снег, 30%") == 0);
    r.now.prec_type = 0; weather_format_now(&r, 1700000000, &v); CHECK(strcmp(v.precip, "нет") == 0);

    // Каждый текст условий целиком помещается в буфер (кириллица - 2 байта на букву)
    for (int c = 0; c <= 11; c++) {
        r.now.cond = (uint8_t)c;
        weather_format_now(&r, 1700000000, &v);
        CHECK(strcmp(v.cond, weather_cond_text(c)) == 0);
    }
    r.now.cond = 9;

    // Устаревание: ровно 3 ч - ещё свежо, на секунду больше - устарело
    weather_format_now(&r, 1700000000 + 3 * 3600, &v);     CHECK(!v.stale && strstr(v.updated, "устарело") == NULL);
    weather_format_now(&r, 1700000000 + 3 * 3600 + 1, &v); CHECK(v.stale && strstr(v.updated, "(устарело)") != NULL);
    CHECK(weather_is_stale(&r, 1700000000 + 4 * 3600) && !weather_is_stale(NULL, 0));
    weather_report_t nots = r; nots.ts = 0;
    CHECK(!weather_is_stale(&nots, 1700000000 + 99999));
    weather_format_now(&nots, 5, &v); CHECK(strcmp(v.updated, "Обновлено —") == 0);

    // Отсутствующие поля -> «—», минус и ноль различаются
    r.ts = 1700000000;
    r.now.na = WEATHER_NA_TEMP | WEATHER_NA_FEELS | WEATHER_NA_WIND | WEATHER_NA_PRESSURE | WEATHER_NA_CLOUD | WEATHER_NA_COND | WEATHER_NA_PREC;
    weather_format_now(&r, 1700000000, &v);
    CHECK(strcmp(v.temp, "--") == 0 && strcmp(v.feels, "—") == 0 && strcmp(v.wind, "—") == 0);
    CHECK(strcmp(v.pressure, "—") == 0 && strcmp(v.cloud, "—") == 0 && strcmp(v.cond, "—") == 0 && strcmp(v.precip, "—") == 0);
    r.now.na = 0; r.now.temp = 0; weather_format_now(&r, 1700000000, &v); CHECK(strcmp(v.temp, "0") == 0);
    r.now.prec_type = 3; r.now.na = WEATHER_NA_PROB; weather_format_now(&r, 1700000000, &v); CHECK(strcmp(v.precip, "Снег") == 0);

    // Строка прогноза
    weather_part_t p = { .part = 1, .temp = -2, .feels = -6, .wind_x10 = 34, .pressure_mm = 751, .prec_x10 = 4, .cond = 7, .prec_prob_pct = 30 };
    weather_part_view_t pv;
    weather_format_part(&p, &pv);
    CHECK(strcmp(pv.part, "Утро") == 0 && strcmp(pv.cond, "Дожд/снег") == 0);
    CHECK(strcmp(pv.temp, "-2°") == 0 && strcmp(pv.feels, "-6°") == 0);
    CHECK(strcmp(pv.prec_mm, "0.4 мм") == 0 && strcmp(pv.prec_pct, "30%") == 0);
    CHECK(strcmp(pv.wind, "3 м/с") == 0);                  // 3.4 -> 3
    p.wind_x10 = 35; weather_format_part(&p, &pv); CHECK(strcmp(pv.wind, "4 м/с") == 0);     // 3.5 -> 4
    p.prec_x10 = 0; weather_format_part(&p, &pv); CHECK(strcmp(pv.prec_mm, "0 мм") == 0);
    p.prec_x10 = 125; weather_format_part(&p, &pv); CHECK(strcmp(pv.prec_mm, "12.5 мм") == 0);
    p.na = WEATHER_NA_TEMP | WEATHER_NA_COND | WEATHER_NA_PREC | WEATHER_NA_PROB | WEATHER_NA_WIND | WEATHER_NA_FEELS;
    weather_format_part(&p, &pv);
    CHECK(strcmp(pv.temp, "—") == 0 && strcmp(pv.cond, "—") == 0 && strcmp(pv.prec_mm, "—") == 0 && strcmp(pv.wind, "—") == 0);
    TEST_DONE();
}
