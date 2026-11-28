#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * svc_audio - воспроизведение звука через MAX98357A (I2S, режим TX).
 *
 * Распиновка (меняется в svc_audio.c):
 *   BCLK = GPIO1, LRC/WS = GPIO2, DIN = GPIO3, SD (включение усилителя) = GPIO5.
 *
 * Энергосбережение: в простое I2S-канал НЕ существует (создаётся на время
 * воспроизведения и удаляется), SD-пин усилителя = 0 (shutdown), задача звука
 * не живёт. Пока играет звук, I2S держит PM-блокировку - light sleep невозможен.
 *
 * Формат: WAV PCM 8/16/24/32 бит, float32 или IMA ADPCM 4 бита, моно или стерео, 8000..96000 Гц
 * (вывод в 16 бит). Не поддерживаются MP3/AAC внутри WAV и другие виды сжатия.
 * Конвертация: ffmpeg -i in.mp3 -ar 16000 -ac 1 -c:a pcm_s16le out.wav
 */

// Запускает воспроизведение в отдельной задаче и сразу возвращается.
// Если уже что-то играет, оно останавливается. Для путей на SD-карте
// карта монтируется автоматически.
esp_err_t svc_audio_play_file(const char *path);

// Диагностика железа: синус hz Гц на ms миллисекунд (без SD и WAV).
esp_err_t svc_audio_play_tone(uint16_t hz, uint16_t ms);

// Останавливает воспроизведение и ждёт завершения задачи (до ~0.6 с).
void svc_audio_stop(void);

bool svc_audio_is_playing(void);

// Результат последнего воспроизведения (ESP_OK, если закончилось нормально).
esp_err_t svc_audio_last_error(void);

// Параметры последнего открытого файла: "fmt1 16bit 2ch 44100Hz" (для диагностики).
const char *svc_audio_last_info(void);

// Громкость 0..100 (программная, квадратичная кривая). По умолчанию 50.
void svc_audio_set_volume(uint8_t percent);
uint8_t svc_audio_get_volume(void);

#ifdef __cplusplus
}
#endif