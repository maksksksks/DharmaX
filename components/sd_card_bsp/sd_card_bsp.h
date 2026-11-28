#ifndef SD_CARD_BSP_H
#define SD_CARD_BSP_H
#include <stdbool.h>
#include "esp_err.h"
// Точка монтирования FAT. Должна совпадать с тем, что используют экраны и svc_audio.
#define SD_MOUNT_POINT "/sdcard"

// Монтирует карту (идемпотентно: если уже смонтирована, возвращает ESP_OK).
// НЕ форматирует карту при ошибке монтирования.
esp_err_t sd_card_mount(void);
void sd_card_unmount(void);
bool sd_card_is_mounted(void);

void SD_card_Init(void);   // оставлено для совместимости, вызывает sd_card_mount()
float sd_cadr_get_value(void);

esp_err_t s_example_write_file(const char *path, char *data);
esp_err_t s_example_read_file(const char *path,uint8_t *pxbuf,uint32_t *outLen);
esp_err_t s_example_jpeg_file(const char *path,uint8_t *outbuf,uint32_t *outLen);

#endif