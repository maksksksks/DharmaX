// Хостовый тест проверки SD без постоянного монтирования (ТЗ п. 5.2): настоящий sd_card_bsp.c, заглушки IDF в stubs/
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "sd_card_bsp.h"
static int g_has_card = 1, g_mount_calls, g_unmount_calls;
static sdmmc_card_t g_card = { { 15523840, 512 } };
esp_err_t esp_vfs_fat_sdmmc_mount(const char *p, const sdmmc_host_t *h, const void *s, const esp_vfs_fat_sdmmc_mount_config_t *c, sdmmc_card_t **out)
{ g_mount_calls++; if (!g_has_card) return -1; *out = &g_card; return 0; }
esp_err_t esp_vfs_fat_sdcard_unmount(const char *p, sdmmc_card_t *c) { g_unmount_calls++; return 0; }
esp_err_t esp_vfs_fat_info(const char *p, uint64_t *t, uint64_t *f) { *t = 7; *f = 5000000000ULL; return 0; }
void sdmmc_card_print_info(FILE *f, const sdmmc_card_t *c) {}
esp_err_t sdmmc_get_status(sdmmc_card_t *c) { return 0; }
void vTaskDelay(TickType_t t) {}
int xTaskCreate(void (*f)(void *), const char *n, int s, void *a, int p, void *h) { f(a); return 1; }
void vTaskDelete(void *h) {}
#define CHECK(c) do { g_checks++; if (!(c)) { printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); bad++; } } while (0)
static int g_checks;
int main(void)
{
  int bad = 0; sd_card_info_t i;
  // 1. Карты нет в кэше -> valid = false
  CHECK(!sd_card_get_info(&i));
  // 2. Проверка с картой: смонтировала и размонтировала, данные в кэше
  CHECK(sd_card_probe(&i) == 0 && i.valid && i.total_bytes == 15523840ULL * 512 && i.free_bytes == 5000000000ULL);
  CHECK(g_mount_calls == 1 && g_unmount_calls == 1 && !sd_card_is_mounted());
  CHECK(sd_card_get_info(&i) && i.valid);                      // из кэша, карта не смонтирована
  // 3. Карту вынули: проверка обновляет кэш
  g_has_card = 0;
  CHECK(sd_card_probe(&i) != 0 && !i.valid && !sd_card_get_info(&i));
  // 4. Карта смонтирована экраном SD: проверка не размонтирует
  g_has_card = 1; g_mount_calls = g_unmount_calls = 0;
  CHECK(sd_card_mount() == 0 && sd_card_is_mounted());
  CHECK(sd_card_probe(&i) == 0 && i.valid);
  CHECK(g_mount_calls == 1 && g_unmount_calls == 0 && sd_card_is_mounted());   // повторного монтирования нет
  sd_card_unmount();
  CHECK(g_unmount_calls == 1 && !sd_card_is_mounted());
  // 5. Асинхронный вариант
  sd_card_probe_async();
  CHECK(sd_card_get_info(&i) && i.valid && !sd_card_is_mounted());
  printf("test_sd_probe.c: %d проверок, %d ошибок\n", g_checks, bad);
  return bad ? 1 : 0;
}
