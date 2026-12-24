#pragma once
#include <stdio.h>
extern int host_verbose;   // HOST_VERBOSE=1 в окружении включает логи прошивки
#define HOST_LOG(tag, ...) do { if (host_verbose) { printf("[%s] ", tag); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define ESP_LOGE(tag, ...) HOST_LOG(tag, __VA_ARGS__)
#define ESP_LOGW(tag, ...) HOST_LOG(tag, __VA_ARGS__)
#define ESP_LOGI(tag, ...) HOST_LOG(tag, __VA_ARGS__)
#define ESP_LOGD(tag, ...) HOST_LOG(tag, __VA_ARGS__)
