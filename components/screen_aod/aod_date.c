#include "aod_date.h"

#include <stdio.h>

// Индекс = tm_wday (0 = воскресенье)
static const char *const k_wday[7] = {"Вс", "Пн", "Вт", "Ср", "Чт", "Пт", "Сб"};

// Индекс = tm_mon (0 = январь), родительный падеж
static const char *const k_month[12] = {
    "января", "февраля", "марта", "апреля", "мая", "июня",
    "июля", "августа", "сентября", "октября", "ноября", "декабря",
};

size_t aod_format_date(char *buf, size_t size, const struct tm *tm)
{
    if (buf == NULL || size == 0) return 0;
    buf[0] = '\0';
    if (tm == NULL) return 0;
    // Неверные поля (мусор из tm) не должны выводить за границы таблиц
    const int wd = (tm->tm_wday >= 0 && tm->tm_wday < 7) ? tm->tm_wday : 0;
    const int mo = (tm->tm_mon >= 0 && tm->tm_mon < 12) ? tm->tm_mon : 0;
    int n = snprintf(buf, size, "%s, %d %s", k_wday[wd], tm->tm_mday, k_month[mo]);
    if (n < 0) { buf[0] = '\0'; return 0; }
    return (size_t)n < size ? (size_t)n : size - 1;
}
