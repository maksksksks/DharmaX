#pragma once

#include <stdbool.h>
#include <stdint.h>

/**
 * Локальный ход позиции трека (ТЗ п. 3.6): приложение шлёт `pos` редко, между пакетами
 * экран сам прибавляет прошедшее время. Чистая арифметика без LVGL: тестируется на хосте.
 * Время - миллисекунды монотонного тика (lv_tick_get()); вычитание беззнаковое, переполнение
 * 32 бит (~49 суток) безопасно.
 */
typedef struct {
    uint32_t pos_ms_at_packet;   // позиция в момент опорной точки
    uint32_t packet_tick_ms;     // тик опорной точки
    uint32_t dur_ms;             // длительность, 0 = неизвестна (без ограничения сверху)
    bool playing;
} player_clock_t;

/** Новая опорная точка: пришёл пакет media или пользователь нажал play/pause. */
void player_clock_set(player_clock_t *c, uint32_t pos_ms, uint32_t dur_ms, bool playing, uint32_t now_ms);

/** Текущая позиция: при паузе - опорная, при воспроизведении - опорная + прошедшее, не больше длительности. */
uint32_t player_clock_pos_ms(const player_clock_t *c, uint32_t now_ms);
