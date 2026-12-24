// Хостовый тест формата даты AOD (ТЗ п. 3.2)
#include <string.h>
#include <time.h>
#include "test_common.h"
#include "aod_date.h"

static void fmt(int y, int mon, int day, char *out, size_t n)
{
    struct tm t;
    memset(&t, 0, sizeof(t));
    t.tm_year = y - 1900; t.tm_mon = mon - 1; t.tm_mday = day; t.tm_hour = 12;
    timegm(&t);                                  // заполняет tm_wday
    aod_format_date(out, n, &t);
}

int main(void)
{
    char b[32];
    fmt(2025, 11, 28, b, sizeof(b)); CHECK(strcmp(b, "Пт, 28 ноября") == 0);   // пример из ТЗ
    fmt(2025, 1, 1, b, sizeof(b));   CHECK(strcmp(b, "Ср, 1 января") == 0);
    fmt(2024, 2, 29, b, sizeof(b));  CHECK(strcmp(b, "Чт, 29 февраля") == 0);
    fmt(2025, 3, 2, b, sizeof(b));   CHECK(strcmp(b, "Вс, 2 марта") == 0);
    fmt(2025, 12, 31, b, sizeof(b)); CHECK(strcmp(b, "Ср, 31 декабря") == 0);

    // Самая длинная строка помещается в метку 280 px шрифтом 26: проверяем длину в байтах (буфер 32)
    size_t maxlen = 0;
    for (int m = 1; m <= 12; m++)
        for (int d = 1; d <= 28; d++) {
            fmt(2025, m, d, b, sizeof(b));
            size_t n = strlen(b);
            if (n > maxlen) maxlen = n;
        }
    CHECK(maxlen < sizeof(b));
    printf("  макс. длина даты: %zu байт\n", maxlen);

    // Мусорный tm не выходит за таблицы; маленький буфер терминируется
    struct tm bad; memset(&bad, 0, sizeof(bad)); bad.tm_wday = 99; bad.tm_mon = -5; bad.tm_mday = 7;
    aod_format_date(b, sizeof(b), &bad); CHECK(strlen(b) > 0);
    char tiny[6]; fmt(2025, 11, 28, tiny, sizeof(tiny)); CHECK(strlen(tiny) < sizeof(tiny));
    CHECK(aod_format_date(NULL, 0, NULL) == 0);
    TEST_DONE();
}
