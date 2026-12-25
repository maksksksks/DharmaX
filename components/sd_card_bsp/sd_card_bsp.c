#include <stdio.h>
#include <string.h>
#include <sys/unistd.h>
#include <sys/stat.h>
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "driver/sdmmc_host.h"
#include "sd_card_bsp.h"
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define PIN_NUM_MISO  40
#define PIN_NUM_MOSI  39
#define PIN_NUM_CLK   41
#define PIN_NUM_CS    38
#define EXAMPLE_MAX_CHAR_SIZE    64  //读取数据的最大值

sdmmc_card_t *card = NULL;

// ---------------------------------------------------------------------------
// Проверка карты без «владельца» (для экранов «Система», меню USB): карту монтирует на время проверки и
// размонтирует обратно, если её тем временем не взял экран SD или аудио (s_external).
// ---------------------------------------------------------------------------
static volatile bool s_probe_busy = false;    // идёт проверка: публичный sd_card_mount() подождёт, чтобы не смонтировать дважды
static bool s_external = false;               // карту смонтировал кто-то через публичный sd_card_mount()
static bool s_pinned = false;                 // карту держат смонтированной из настроек: экраны её не размонтируют
static bool s_pin_restore = false;            // на время USB-диска закрепление снято, после него - вернуть
static sd_card_info_t s_cache = { 0 };        // результат последней проверки (карта не смонтирована - берём отсюда)

// Хост и слот SDMMC: общая конфигурация для монтирования FATFS и для «сырого» доступа (режим USB-диск)
static void host_slot_config(sdmmc_host_t *host, sdmmc_slot_config_t *slot)
{
  *host = (sdmmc_host_t)SDMMC_HOST_DEFAULT();
  // 20 МГц: по 1-bit через GPIO-матрицу надёжнее, чем 40, и тока меньше. Для аудио/списков хватает.
  host->max_freq_khz = SDMMC_FREQ_DEFAULT;

  *slot = (sdmmc_slot_config_t)SDMMC_SLOT_CONFIG_DEFAULT();
  slot->width = 1;                    // на плате заведены CLK, CMD, D0 (D1/D2 подтянуты)
  slot->clk = PIN_NUM_CLK;
  slot->cmd = PIN_NUM_MOSI;
  slot->d0 = PIN_NUM_MISO;
  slot->flags |= SDMMC_SLOT_FLAG_INTERNAL_PULLUP;
}

static sdmmc_card_t *s_raw_card = NULL;       // карта, открытая без FATFS (отдана USB-хосту); card при этом NULL

static esp_err_t do_mount(void)
{
  if (card != NULL) return ESP_OK;
  if (s_raw_card != NULL) return ESP_ERR_INVALID_STATE;     // карту держит USB-диск

  esp_vfs_fat_sdmmc_mount_config_t mount_config =
  {
    // ВАЖНО: раньше было true - при любой ошибке монтирования карта форматировалась!
    .format_if_mount_failed = false,
    .max_files = 5,
    .allocation_unit_size = 16 * 1024
  };

  sdmmc_host_t host;
  sdmmc_slot_config_t slot_config;
  host_slot_config(&host, &slot_config);

  esp_err_t err = esp_vfs_fat_sdmmc_mount(SD_MOUNT_POINT, &host, &slot_config, &mount_config, &card);
  if (err != ESP_OK)
  {
    card = NULL;
    printf("sd_card_mount: %s\n", esp_err_to_name(err));
    return err;
  }
  sdmmc_card_print_info(stdout, card);
  return ESP_OK;
}

static void do_unmount(void)
{
  if (card == NULL) return;
  esp_vfs_fat_sdcard_unmount(SD_MOUNT_POINT, card);
  card = NULL;
}

esp_err_t sd_card_mount(void)
{
  // Идёт проверка (она монтирует карту на доли секунды): ждём её окончания, но не дольше 1.5 с
  for (int i = 0; s_probe_busy && i < 150; i++) vTaskDelay(pdMS_TO_TICKS(10));
  const esp_err_t err = do_mount();
  if (err == ESP_OK) s_external = true;         // дальше карту держит вызвавший, проверка её не размонтирует
  return err;
}

void sd_card_unmount(void)
{
  if (s_pinned) return;                         // закреплена в настройках: экран SD/плеер её не отпускают
  s_external = false;
  do_unmount();
}

esp_err_t sd_card_pin(void)
{
  if (s_raw_card != NULL) return ESP_ERR_INVALID_STATE;       // карта отдана USB-диску
  for (int i = 0; s_probe_busy && i < 150; i++) vTaskDelay(pdMS_TO_TICKS(10));
  const esp_err_t err = do_mount();
  if (err == ESP_OK) { s_pinned = true; s_external = true; }
  return err;
}

void sd_card_unpin(void)
{
  s_pinned = false;
  s_external = false;
  do_unmount();                                 // «извлечь»: размонтировать сразу
}

sd_card_state_t sd_card_get_state(void)
{
  if (s_raw_card != NULL) return SD_STATE_USB;
  if (card != NULL) return s_pinned ? SD_STATE_PINNED : SD_STATE_MOUNTED;
  return SD_STATE_IDLE;
}

bool sd_card_is_usb_owned(void)
{
  return s_raw_card != NULL;
}

esp_err_t sd_card_raw_open(sdmmc_card_t **out)
{
  if (out == NULL) return ESP_ERR_INVALID_ARG;
  if (s_raw_card != NULL) { *out = s_raw_card; return ESP_OK; }
  for (int i = 0; s_probe_busy && i < 150; i++) vTaskDelay(pdMS_TO_TICKS(10));
  // Карта целиком переходит USB-хосту: FATFS часов снимаем принудительно (даже закреплённую в настройках),
  // закрепление вернём в sd_card_raw_close()
  if (card != NULL) {
    s_pin_restore = s_pinned;
    s_pinned = false;
    s_external = false;
    do_unmount();
  }

  sdmmc_host_t host;
  sdmmc_slot_config_t slot;
  host_slot_config(&host, &slot);

  esp_err_t err = sdmmc_host_init();
  if (err != ESP_OK) return err;
  err = sdmmc_host_init_slot(host.slot, &slot);
  if (err != ESP_OK) { sdmmc_host_deinit(); return err; }

  sdmmc_card_t *c = calloc(1, sizeof(sdmmc_card_t));
  if (c == NULL) { sdmmc_host_deinit(); return ESP_ERR_NO_MEM; }
  err = sdmmc_card_init(&host, c);
  if (err != ESP_OK) { free(c); sdmmc_host_deinit(); return err; }

  s_raw_card = c;
  *out = c;
  return ESP_OK;
}

void sd_card_raw_close(void)
{
  if (s_raw_card == NULL) return;
  sdmmc_host_deinit();
  free(s_raw_card);
  s_raw_card = NULL;
  if (s_pin_restore) {                          // карта была закреплена до USB-диска - вернуть
    s_pin_restore = false;
    if (do_mount() == ESP_OK) { s_pinned = true; s_external = true; }
  }
}

static void fill_info(sd_card_info_t *i)
{
  memset(i, 0, sizeof(*i));
  if (card == NULL && s_raw_card != NULL) {                 // карта отдана USB-хосту: объём известен, свободное - нет
    i->valid = true;
    i->total_bytes = (uint64_t)s_raw_card->csd.capacity * s_raw_card->csd.sector_size;
    return;
  }
  if (card == NULL) return;
  i->valid = true;
  i->total_bytes = (uint64_t)card->csd.capacity * card->csd.sector_size;
  uint64_t total = 0, free_b = 0;
  if (esp_vfs_fat_info(SD_MOUNT_POINT, &total, &free_b) == ESP_OK) i->free_bytes = free_b;
}

esp_err_t sd_card_probe(sd_card_info_t *out)
{
  if (__sync_lock_test_and_set(&s_probe_busy, true)) {          // уже проверяют: отдаём прошлый результат
    if (out) sd_card_get_info(out);
    return ESP_ERR_INVALID_STATE;
  }
  esp_err_t err = ESP_OK;
  bool we_mounted = false;
  if (s_raw_card != NULL) {                                      // карта у USB-диска: не трогаем, берём живые данные
    fill_info(&s_cache);
    if (out) *out = s_cache;
    __sync_lock_release(&s_probe_busy);
    return ESP_OK;
  }
  if (card == NULL) {
    err = do_mount();
    we_mounted = (err == ESP_OK);
  }
  fill_info(&s_cache);                                           // карты нет - valid = false
  if (out) *out = s_cache;
  if (we_mounted && !s_external) do_unmount();
  __sync_lock_release(&s_probe_busy);
  return err;
}

static void probe_task(void *arg)
{
  (void)arg;
  sd_card_probe(NULL);
  vTaskDelete(NULL);
}

void sd_card_probe_async(void)
{
  if (s_probe_busy) return;
  xTaskCreate(probe_task, "sd_probe", 4096, NULL, 3, NULL);
}

bool sd_card_get_info(sd_card_info_t *out)
{
  if (card != NULL || s_raw_card != NULL) fill_info(out);   // смонтирована/открыта - данные живые
  else *out = s_cache;                            // нет - результат последней проверки
  return out->valid;
}

bool sd_card_is_mounted(void) { return card != NULL; }

void SD_card_Init(void) { (void)sd_card_mount(); }
float sd_cadr_get_value(void)
{
  if(card != NULL)
  {
    return (float)(card->csd.capacity)/2048/1024; //G
  }
  else
  return 0;
}

/*写数据
path:路径
data:数据
*/
esp_err_t s_example_write_file(const char *path, char *data)
{
  esp_err_t err;
  if(card == NULL)
  {
    return ESP_ERR_NOT_FOUND;
  }
  err = sdmmc_get_status(card); //先检查是否有SD卡
  if(err != ESP_OK)
  {
    return err;
  }
  FILE *f = fopen(path, "w"); //获取路径地址
  if(f == NULL)
  {
    printf("path:Write Wrong path\n");
    return ESP_ERR_NOT_FOUND;
  }
  fprintf(f, data); //写入
  fclose(f);
  return ESP_OK;
}
/*
读数据
path:路径
*/
esp_err_t s_example_read_file(const char *path,uint8_t *pxbuf,uint32_t *outLen)
{
  esp_err_t err;
  if(card == NULL)
  {
    printf("path:card == NULL\n");
    return ESP_ERR_NOT_FOUND;
  }
  err = sdmmc_get_status(card); //先检查是否有SD卡
  if(err != ESP_OK)
  {
    printf("path:card == NO\n");
    return err;
  }
  FILE *f = fopen(path, "rb");
  if (f == NULL)
  {
    printf("path:Read Wrong path\n");
    return ESP_ERR_NOT_FOUND;
  }
  fseek(f, 0, SEEK_END);     //把指针移到最后面
  uint32_t unlen = ftell(f);
  //fgets(pxbuf, unlen, f); //读取 文本
  fseek(f, 0, SEEK_SET); //把指针移到最前面
  uint32_t poutLen = fread((void *)pxbuf,1,unlen,f);
  printf("pxlen: %ld,outLen: %ld\n",unlen,poutLen);
  *outLen = poutLen;
  fclose(f);
  return ESP_OK;
}
/*
*s_example_jpeg_file：读取jpeg图片的数据函数
path：需要打开的文件路径
intbuf：读取到的数据缓冲区
outlen：缓冲区的字节数
*/
esp_err_t s_example_jpeg_file(const char *path,uint8_t *outbuf,uint32_t *outLen)
{
  esp_err_t err;
  if(card == NULL)
  {
    printf("ok1\n");
    return ESP_ERR_NOT_FOUND;
  }
  err = sdmmc_get_status(card); //先检查是否有SD卡
  if(err != ESP_OK)
  {
    printf("ok2\n");
    return err;
  }
  FILE *f = fopen(path, "rb"); //使用二进制读取数据
  if(f == NULL)
  {
    printf("ok3\n");
    return ESP_ERR_NOT_FOUND;
  }
  fseek(f, 0, SEEK_END);      //把指针移到最后面
  uint32_t unlen = ftell(f);  //返回指针当前的位置
  fseek(f, 0, SEEK_SET);      //把指针移到最前面
  uint32_t poutLen = fread((void *)outbuf,1,unlen,f); //读取二进制数据
  if(poutLen != unlen)
  return ESP_ERR_NOT_FOUND;
  *outLen = poutLen;
  fclose(f);                //关闭文件
  return ESP_OK;
}
/*
struct stat st;
stat(file_foo, &st);//获取文件信息 成功返回0  file_foo是字符串，文件名字需要后缀 可以表示是不是有该文件
unlink(file_foo);//删除文件 成功返回0
rename(char*,char*);//重命名文件
esp_vfs_fat_sdcard_format();//格式化
esp_vfs_fat_sdcard_unmount(mount_point, card);//卸载vfs
FILE *fopen(const char *filename, const char *mode);
"w": 以写入模式打开文件，如果文件存在，则清空文件内容；如果文件不存在，则创建新文件。
"a": 以追加模式打开文件，如果文件不存在，则创建新文件。
mkdir(dirname, mode);创建文件夹

读取其他不是文本类型数据"rb" 模式用于以只读和二进制的方式打开文件，适用于图像等二进制文件。
如果你只使用 "r"，则会以文本模式打开文件，这可能导致读取二进制文件时出现数据损坏或错误。
因此，对于图像文件（如 JPEG、PNG 等），你应该使用 "rb" 模式来确保正确读取文件内容。
b转换成二进制
通过下面两个函数可以进行文件大小返回
  fseek(file, 0, SEEK_END)：将文件指针移动到文件的末尾。
  ftell(file)；返回当前文件的指针位置，就是文件大小，按字节算
*/