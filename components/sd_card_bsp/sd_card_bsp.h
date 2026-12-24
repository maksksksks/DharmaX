#ifndef SD_CARD_BSP_H
#define SD_CARD_BSP_H
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "sdmmc_cmd.h"      // sdmmc_card_t в sd_card_raw_open()
// Точка монтирования FAT. Должна совпадать с тем, что используют экраны и svc_audio.
#define SD_MOUNT_POINT "/sdcard"

// Монтирует карту (идемпотентно: если уже смонтирована, возвращает ESP_OK).
// НЕ форматирует карту при ошибке монтирования.
esp_err_t sd_card_mount(void);
void sd_card_unmount(void);
bool sd_card_is_mounted(void);

// ---- Сведения о карте без постоянного монтирования ----
// Карту монтирует только экран SD (и аудио) - на остальных экранах sd_card_is_mounted() всегда false. Для «Системы»
// и меню USB есть проверка: монтирует карту на доли секунды, запоминает объём и размонтирует (если её не взял экран SD).
typedef struct {
  bool valid;               // карта есть и читается
  uint64_t total_bytes;
  uint64_t free_bytes;      // 0, если файловая система не прочиталась
} sd_card_info_t;

// Блокирующая проверка (до ~1 с): НЕ вызывать из задачи LVGL под блокировкой. Возвращает ESP_OK, если карта найдена.
esp_err_t sd_card_probe(sd_card_info_t *out);
// То же в отдельной короткой задаче; результат появится в sd_card_get_info() через долю секунды.
void sd_card_probe_async(void);
// Живые данные, если карта смонтирована, иначе результат последней проверки. true - карта есть.
bool sd_card_get_info(sd_card_info_t *out);

// ---- «Сырой» доступ к карте без FATFS (режим «USB-диск»: карту целиком отдают USB-хосту) ----
// Перед открытием карта должна быть размонтирована (sd_card_unmount()). Пока карта открыта так, sd_card_mount() и
// sd_card_probe() её не трогают. sd_card_raw_close() освобождает хост SDMMC.
esp_err_t sd_card_raw_open(sdmmc_card_t **out);
void sd_card_raw_close(void);

void SD_card_Init(void);   // оставлено для совместимости, вызывает sd_card_mount()
float sd_cadr_get_value(void);

esp_err_t s_example_write_file(const char *path, char *data);
esp_err_t s_example_read_file(const char *path,uint8_t *pxbuf,uint32_t *outLen);
esp_err_t s_example_jpeg_file(const char *path,uint8_t *outbuf,uint32_t *outLen);

#endif