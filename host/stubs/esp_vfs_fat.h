#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include "esp_err.h"
typedef struct { struct { uint32_t capacity, sector_size; } csd; } sdmmc_card_t;
typedef struct { bool format_if_mount_failed; int max_files; size_t allocation_unit_size; } esp_vfs_fat_sdmmc_mount_config_t;
typedef struct { int max_freq_khz; } sdmmc_host_t;
typedef struct { int width, clk, cmd, d0, flags; } sdmmc_slot_config_t;
#define SDMMC_HOST_DEFAULT() ((sdmmc_host_t){0})
#define SDMMC_SLOT_CONFIG_DEFAULT() ((sdmmc_slot_config_t){0})
#define SDMMC_FREQ_DEFAULT 20000
#define SDMMC_SLOT_FLAG_INTERNAL_PULLUP 1
esp_err_t esp_vfs_fat_sdmmc_mount(const char *, const sdmmc_host_t *, const void *, const esp_vfs_fat_sdmmc_mount_config_t *, sdmmc_card_t **);
esp_err_t esp_vfs_fat_sdcard_unmount(const char *, sdmmc_card_t *);
esp_err_t esp_vfs_fat_info(const char *, uint64_t *, uint64_t *);
