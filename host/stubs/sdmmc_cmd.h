#pragma once
#include "esp_vfs_fat.h"
void sdmmc_card_print_info(FILE *, const sdmmc_card_t *);
esp_err_t sdmmc_get_status(sdmmc_card_t *);
