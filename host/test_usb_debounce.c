// Хостовый тест антидребезга USB (ТЗ п. 5.1): чистая логика usb_debounce.c
#include <stdint.h>
#include "test_common.h"
#include "usb_debounce.h"

int main(void)
{
    usb_debounce_t d;
    usb_debounce_init(&d, false);

    // Покой: нет изменений - нет событий
    CHECK(usb_debounce_feed(&d, false, 0) == USB_DEB_NONE && !usb_debounce_pending(&d));
    CHECK(usb_debounce_feed(&d, false, 1000) == USB_DEB_NONE);

    // Подключение: первый замер - кандидат, событие только после 300 мс
    CHECK(usb_debounce_feed(&d, true, 2000) == USB_DEB_NONE && usb_debounce_pending(&d));
    CHECK(usb_debounce_feed(&d, true, 2299) == USB_DEB_NONE && usb_debounce_pending(&d));     // 299 мс - рано
    CHECK(usb_debounce_feed(&d, true, 2300) == USB_DEB_PLUGGED);                              // ровно 300 мс
    CHECK(!usb_debounce_pending(&d) && d.stable);
    CHECK(usb_debounce_feed(&d, true, 3300) == USB_DEB_NONE);                                 // повтор того же уровня - тишина

    // Дребезг при подключении: мигнуло и вернулось - события нет
    usb_debounce_init(&d, false);
    CHECK(usb_debounce_feed(&d, true, 100) == USB_DEB_NONE && usb_debounce_pending(&d));
    CHECK(usb_debounce_feed(&d, false, 250) == USB_DEB_NONE && !usb_debounce_pending(&d));    // кандидат сброшен
    CHECK(usb_debounce_feed(&d, true, 1250) == USB_DEB_NONE && usb_debounce_pending(&d));     // заново, отсчёт с нуля
    CHECK(usb_debounce_feed(&d, true, 1549) == USB_DEB_NONE);
    CHECK(usb_debounce_feed(&d, true, 1550) == USB_DEB_PLUGGED);

    // Отключение: то же самое в обратную сторону
    CHECK(usb_debounce_feed(&d, false, 5000) == USB_DEB_NONE && usb_debounce_pending(&d));
    CHECK(usb_debounce_feed(&d, false, 5300) == USB_DEB_UNPLUGGED);
    CHECK(!d.stable);

    // Короткий провал во время работы (кабель дёрнули) не даёт ложного «отключено»
    usb_debounce_init(&d, true);
    CHECK(usb_debounce_feed(&d, false, 100) == USB_DEB_NONE);
    CHECK(usb_debounce_feed(&d, true, 200) == USB_DEB_NONE && d.stable && !usb_debounce_pending(&d));

    // Переполнение 32-битного тика не ломает разность
    usb_debounce_init(&d, false);
    CHECK(usb_debounce_feed(&d, true, 0xFFFFFF00u) == USB_DEB_NONE);
    CHECK(usb_debounce_feed(&d, true, 0x00000100u) == USB_DEB_PLUGGED);                       // 512 мс спустя, через границу тика
    usb_debounce_init(&d, false);
    usb_debounce_feed(&d, true, 0xFFFFFFF0u);
    CHECK(usb_debounce_feed(&d, true, 0x00000020u) == USB_DEB_NONE);                          // 48 мс через границу - рано
    CHECK(usb_debounce_feed(&d, true, 0x0000012Du) == USB_DEB_PLUGGED);                       // 317 мс - можно

    // Типичный цикл опроса: раз в 1 с + повторный замер через 300 мс
    usb_debounce_init(&d, false);
    uint32_t t = 0;
    int plugged = 0, unplugged = 0;
    for (int sec = 0; sec < 10; sec++) {
        bool level = sec >= 3 && sec < 7;                       // кабель воткнут с 3-й по 6-ю секунду
        t = sec * 1000;
        usb_deb_event_t e = usb_debounce_feed(&d, level, t);
        if (usb_debounce_pending(&d)) e = usb_debounce_feed(&d, level, t + USB_DEBOUNCE_MS);
        if (e == USB_DEB_PLUGGED) plugged++;
        if (e == USB_DEB_UNPLUGGED) unplugged++;
    }
    CHECK(plugged == 1 && unplugged == 1);
    TEST_DONE();
}
