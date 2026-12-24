// Хостовый тест хода позиции плеера (ТЗ п. 3.6)
#include <stdint.h>
#include "test_common.h"
#include "player_clock.h"

int main(void)
{
    player_clock_t c;

    // Воспроизведение: позиция идёт сама между пакетами
    player_clock_set(&c, 30000, 200000, true, 1000);
    CHECK(player_clock_pos_ms(&c, 1000) == 30000);
    CHECK(player_clock_pos_ms(&c, 1000 + 5000) == 35000);
    CHECK(player_clock_pos_ms(&c, 1000 + 61000) == 91000);

    // Не больше длительности
    CHECK(player_clock_pos_ms(&c, 1000 + 999999) == 200000);

    // Пауза: позиция стоит
    player_clock_set(&c, 42000, 200000, false, 5000);
    CHECK(player_clock_pos_ms(&c, 5000) == 42000);
    CHECK(player_clock_pos_ms(&c, 5000 + 30000) == 42000);

    // Нажатие паузы: опорная точка = позиция в момент нажатия, потом пауза не "убегает"
    player_clock_set(&c, 10000, 100000, true, 0);
    uint32_t at_press = player_clock_pos_ms(&c, 7000);          // 17000
    player_clock_set(&c, at_press, c.dur_ms, false, 7000);
    CHECK(player_clock_pos_ms(&c, 7000 + 20000) == 17000);
    // Возобновление с той же позиции
    player_clock_set(&c, player_clock_pos_ms(&c, 27000), c.dur_ms, true, 27000);
    CHECK(player_clock_pos_ms(&c, 27000 + 3000) == 20000);

    // Переполнение 32-битного тика не ломает прирост
    player_clock_set(&c, 1000, 0, true, 0xFFFFFF00u);
    CHECK(player_clock_pos_ms(&c, 0x00000100u) == 1000 + 0x200);

    // Длительность неизвестна (0): без ограничения сверху; позиция больше длительности зажимается при установке
    player_clock_set(&c, 5000, 0, true, 0);
    CHECK(player_clock_pos_ms(&c, 600000) == 605000);
    player_clock_set(&c, 500000, 100000, false, 0);
    CHECK(player_clock_pos_ms(&c, 0) == 100000);

    TEST_DONE();
}
