#pragma once
#include "lvgl.h"
#define RENDER_W 280
#define RENDER_H 456

// Инициализация LVGL с виртуальным дисплеем 280x456 RGB565 (как на плате)
void render_init(void);
// Прогон таймеров/перерисовки и запись кадра в PNG-совместимый PPM
void render_snapshot(const char *path_ppm);

// Сдвиг виртуального времени (для проверки lv_timer): прогоняет таймеры по 50 мс
void render_advance_ms(uint32_t ms);

// Эмуляция указателя (касание/свайп): живой индев LVGL с виртуальным тачем
void render_indev_init(void);
void render_touch(int x, int y, bool pressed);
// Свайп из (x0,y0) в (x1,y1) за steps шагов по 20 мс, затем отпускание и 600 мс на инерцию/жест
void render_swipe(int x0, int y0, int x1, int y1, int steps);
