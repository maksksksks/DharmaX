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
// FATFS часов при открытии снимается принудительно (в том числе закреплённая в настройках; после sd_card_raw_close()
// закрепление возвращается). Пока карта открыта так, sd_card_mount()/sd_card_pin() отказывают, sd_card_probe() её не трогает.
esp_err_t sd_card_raw_open(sdmmc_card_t **out);
void sd_card_raw_close(void);

// ---- Кто сейчас владеет картой ----
// Сервис карты - единственное место, где она монтируется. Пока карта отдана USB-диску (SD_STATE_USB), sd_card_mount()
// и sd_card_pin() отказывают всем остальным (ESP_ERR_INVALID_STATE), sd_card_probe() её не трогает.
typedef enum {
  SD_STATE_IDLE = 0,        // не смонтирована; экраны монтируют по необходимости
  SD_STATE_MOUNTED,         // смонтирована экраном SD/плеером на время работы
  SD_STATE_PINNED,          // смонтирована из настроек и остаётся смонтированной, пока её не извлекут там же
  SD_STATE_USB,             // карту целиком держит USB-хост (режим «USB-диск»)
} sd_card_state_t;

sd_card_state_t sd_card_get_state(void);
bool sd_card_is_usb_owned(void);

// Кнопка в настройках: смонтировать и держать (sd_card_unmount() от экранов при этом игнорируется)...
esp_err_t sd_card_pin(void);
// ...и «извлечь»: размонтировать сразу (экран SD и плеер в это время закрыты - настройки открыты вместо них).
void sd_card_unpin(void);

void SD_card_Init(void);   // оставлено для совместимости, вызывает sd_card_mount()
float sd_cadr_get_value(void);

esp_err_t s_example_write_file(const char *path, char *data);
esp_err_t s_example_read_file(const char *path,uint8_t *pxbuf,uint32_t *outLen);
esp_err_t s_example_jpeg_file(const char *path,uint8_t *outbuf,uint32_t *outLen);

#endif