#include "svc_audio.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sd_card_bsp.h"
#include <math.h>
#include "esp_pm.h"
#include "sdkconfig.h"

static const char *TAG = "SVC_AUDIO";

// ---- распиновка MAX98357A ----
#define AUDIO_PIN_BCLK   GPIO_NUM_1
#define AUDIO_PIN_WS     GPIO_NUM_2
#define AUDIO_PIN_DIN    GPIO_NUM_3
#define AUDIO_PIN_SD     GPIO_NUM_5     // 0 = shutdown, 1 = усилитель включён

// ---- параметры ----
#define AUDIO_FRAMES_PER_CHUNK  512
#define AUDIO_PREROLL_MS        40      // тактирование без звука до включения усилителя
#define AUDIO_WAKE_MS           60      // тишина после SD=1 (усилитель выходит из shutdown)
#define AUDIO_TAIL_MS           60      // тишина перед SD=0 (без щелчка в конце)
#define AUDIO_MIN_RATE          8000
#define AUDIO_MAX_RATE          96000
#define AUDIO_TASK_STACK        6144
#define AUDIO_TASK_PRIO         4

static volatile bool s_playing = false;
static volatile bool s_stop = false;
static volatile esp_err_t s_last_err = ESP_OK;
static volatile uint8_t s_volume = 50;
static bool s_gpio_ready = false;
static char s_path[256];
static bool s_is_tone = false;
static uint16_t s_tone_hz = 1000, s_tone_ms = 1000;
#if CONFIG_PM_ENABLE
// Явные PM-блокировки на время звука: тактирование I2S не должно пропадать при DFS/light sleep.
static esp_pm_lock_handle_t s_lock_apb = NULL, s_lock_nols = NULL;
#endif

typedef struct {
    uint16_t channels;
    uint16_t bits;
    uint32_t rate;
    uint32_t data_len;      // 0 / 0xFFFFFFFF = до конца файла
    bool is_float;          // 32-bit IEEE float
    bool adpcm;             // IMA ADPCM (fmt 0x11), 4 бита
    uint16_t block_align;   // размер блока ADPCM в байтах
} wav_info_t;

// Параметры последнего файла (для вывода на экран: консоль в сне недоступна).
static char s_info[64] = "";

// ---------------------------------------------------------------------------
static void audio_gpio_init_once(void)
{
    if (s_gpio_ready) return;
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << AUDIO_PIN_SD,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io);
    gpio_set_level(AUDIO_PIN_SD, 0);
    s_gpio_ready = true;
}

static inline uint32_t rd32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static inline uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

static esp_err_t wav_parse(FILE *f, wav_info_t *w)
{
    uint8_t hdr[12];
    if (fread(hdr, 1, 12, f) != 12 || memcmp(hdr, "RIFF", 4) != 0 || memcmp(hdr + 8, "WAVE", 4) != 0) {
        return ESP_ERR_INVALID_ARG;
    }
    bool have_fmt = false;
    for (;;) {
        uint8_t ch[8];
        if (fread(ch, 1, 8, f) != 8) return ESP_ERR_NOT_FOUND;       // нет data
        uint32_t sz = rd32(ch + 4);

        if (memcmp(ch, "fmt ", 4) == 0) {
            uint8_t fmt[64];
            if (sz < 16 || sz > sizeof(fmt)) return ESP_ERR_INVALID_SIZE;
            if (fread(fmt, 1, sz, f) != sz) return ESP_FAIL;
            uint16_t tag = rd16(fmt);
            if (tag == 0xFFFE && sz >= 26) tag = rd16(fmt + 24);       // extensible: реальный тип в SubFormat
            w->channels = rd16(fmt + 2);
            w->rate = rd32(fmt + 4);
            w->bits = rd16(fmt + 14);
            w->is_float = (tag == 3);
            w->adpcm = (tag == 0x11);
            w->block_align = rd16(fmt + 12);
            snprintf(s_info, sizeof(s_info), "fmt%u %ubit %uch %luHz", tag, w->bits, w->channels,
                     (unsigned long)w->rate);
            if (tag != 1 && tag != 3 && tag != 0x11) return ESP_ERR_NOT_SUPPORTED;   // PCM, float, IMA ADPCM
            have_fmt = true;
            if (sz & 1) fseek(f, 1, SEEK_CUR);
        } else if (memcmp(ch, "data", 4) == 0) {
            if (!have_fmt) return ESP_ERR_INVALID_STATE;
            w->data_len = sz;
            break;
        } else {
            fseek(f, (long)sz + (sz & 1), SEEK_CUR);                  // LIST, fact и т.п.
        }
    }
    if (w->channels != 1 && w->channels != 2) return ESP_ERR_NOT_SUPPORTED;
    if (w->adpcm) {
        const size_t min_blk = 4u * w->channels + (w->channels == 2 ? 4u : 0u);
        if (w->bits != 4 || w->block_align < min_blk || w->block_align > 4096) return ESP_ERR_NOT_SUPPORTED;
    } else if (w->is_float ? (w->bits != 32) : (w->bits != 8 && w->bits != 16 && w->bits != 24 && w->bits != 32)) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    if (w->rate < AUDIO_MIN_RATE || w->rate > AUDIO_MAX_RATE) return ESP_ERR_NOT_SUPPORTED;
    return ESP_OK;
}

// ---- IMA ADPCM (WAVE_FORMAT_DVI_ADPCM, 0x11) ----
static const int8_t k_ima_index[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
static const int16_t k_ima_step[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107,
    118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
    6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
    32767};

static inline int16_t ima_nibble(uint8_t nib, int *pred, int *idx)
{
    const int step = k_ima_step[*idx];
    int diff = step >> 3;
    if (nib & 1) diff += step >> 2;
    if (nib & 2) diff += step >> 1;
    if (nib & 4) diff += step;
    *pred += (nib & 8) ? -diff : diff;
    if (*pred > 32767) *pred = 32767;
    if (*pred < -32768) *pred = -32768;
    *idx += k_ima_index[nib & 7];
    if (*idx < 0) *idx = 0;
    if (*idx > 88) *idx = 88;
    return (int16_t)*pred;
}

// Декодирует один блок в интерливленный int16; возвращает число кадров.
static size_t ima_decode_block(const uint8_t *b, size_t len, int ch, int16_t *out)
{
    if (ch == 1) {
        if (len < 4) return 0;
        int pred = (int16_t)(b[0] | (b[1] << 8)), idx = b[2];
        if (idx > 88) idx = 88;
        size_t n = 0;
        out[n++] = (int16_t)pred;
        for (size_t i = 4; i < len; i++) {
            out[n++] = ima_nibble(b[i] & 0x0F, &pred, &idx);
            out[n++] = ima_nibble(b[i] >> 4, &pred, &idx);
        }
        return n;
    }
    if (len < 8) return 0;
    int pred[2] = {(int16_t)(b[0] | (b[1] << 8)), (int16_t)(b[4] | (b[5] << 8))};
    int idx[2] = {b[2] > 88 ? 88 : b[2], b[6] > 88 ? 88 : b[6]};
    size_t frames = 0;
    out[0] = (int16_t)pred[0];
    out[1] = (int16_t)pred[1];
    frames = 1;
    for (size_t off = 8; off + 8 <= len; off += 8) {           // 4 байта левого канала + 4 байта правого
        for (int c = 0; c < 2; c++) {
            for (int k = 0; k < 4; k++) {
                const uint8_t v = b[off + c * 4 + k];
                out[(frames + k * 2) * 2 + c] = ima_nibble(v & 0x0F, &pred[c], &idx[c]);
                out[(frames + k * 2 + 1) * 2 + c] = ima_nibble(v >> 4, &pred[c], &idx[c]);
            }
        }
        frames += 8;
    }
    return frames;
}

// Один отсчёт любого поддерживаемого формата -> int16.
static inline int32_t read_sample(const uint8_t *p, uint16_t bits, bool is_float)
{
    switch (bits) {
    case 8:  return ((int32_t)p[0] - 128) << 8;
    case 16: return (int16_t)(p[0] | (p[1] << 8));
    case 24: {
        int32_t v = p[0] | (p[1] << 8) | (p[2] << 16);
        if (v & 0x800000) v |= (int32_t)0xFF000000;
        return v >> 8;
    }
    default: {                                   // 32 бита
        if (is_float) {
            float f;
            memcpy(&f, p, sizeof(f));
            if (f > 1.0f) f = 1.0f;
            if (f < -1.0f) f = -1.0f;
            return (int32_t)(f * 32767.0f);
        }
        return (int16_t)(p[2] | (p[3] << 8));    // старшие 16 бит int32
    }
    }
}

static void write_silence(i2s_chan_handle_t tx, uint32_t rate, uint32_t ms)
{
    static const int16_t zeros[256 * 2] = {0};
    uint32_t frames = (uint32_t)((uint64_t)rate * ms / 1000);
    while (frames) {
        uint32_t n = frames > 256 ? 256 : frames;
        size_t wr = 0;
        if (i2s_channel_write(tx, zeros, n * 4, &wr, pdMS_TO_TICKS(500)) != ESP_OK) return;
        frames -= n;
    }
}

static esp_err_t play_internal(const char *path)
{
    esp_err_t err = ESP_OK;
    FILE *f = NULL;
    uint8_t *inb = NULL;
    uint8_t *blk = NULL;       // буфер блока ADPCM (инициализируется ДО первых goto out)
    int16_t *outb = NULL;
    i2s_chan_handle_t tx = NULL;
    bool amp_on = false;

#if CONFIG_PM_ENABLE
    if (!s_lock_apb) esp_pm_lock_create(ESP_PM_APB_FREQ_MAX, 0, "audio_apb", &s_lock_apb);
    if (!s_lock_nols) esp_pm_lock_create(ESP_PM_NO_LIGHT_SLEEP, 0, "audio_nols", &s_lock_nols);
    if (s_lock_apb) esp_pm_lock_acquire(s_lock_apb);
    if (s_lock_nols) esp_pm_lock_acquire(s_lock_nols);
#endif

    const bool tone = (path == NULL);
    float phase = 0.0f;
    wav_info_t w = {0};
    if (tone) {
        // Тест-тон: моно 16 бит 16 кГц, без SD и WAV - проверка железа (усилитель, динамик, I2S).
        w.channels = 1; w.bits = 16; w.rate = 16000;
        w.data_len = (uint32_t)s_tone_ms * 16 * 2;
        ESP_LOGI(TAG, "tone %u Hz, %u ms", s_tone_hz, s_tone_ms);
    } else {
        f = fopen(path, "rb");
        if (!f) { ESP_LOGE(TAG, "fopen(%s) failed", path); err = ESP_ERR_NOT_FOUND; goto out; }
        err = wav_parse(f, &w);
        if (err != ESP_OK) { ESP_LOGE(TAG, "WAV: %s", esp_err_to_name(err)); goto out; }
        ESP_LOGI(TAG, "play %s: %lu Hz, %u bit, %u ch", path, (unsigned long)w.rate, w.bits, w.channels);
    }

    // ADPCM декодируется блоками в 16-бит PCM; дальше всё как для обычного 16-бит.
    size_t max_frames = AUDIO_FRAMES_PER_CHUNK;
    if (w.adpcm) {
        max_frames = (size_t)(w.channels == 1 ? (w.block_align - 4) * 2 + 1 : ((w.block_align - 8) / 8) * 8 + 1);
        if (max_frames < AUDIO_FRAMES_PER_CHUNK) max_frames = AUDIO_FRAMES_PER_CHUNK;
        blk = malloc(w.block_align);
        if (!blk) { err = ESP_ERR_NO_MEM; goto out; }
        w.bits = 16;
    }
    const size_t frame_in = (size_t)w.channels * (w.bits / 8);
    inb = malloc(max_frames * frame_in);
    outb = malloc(AUDIO_FRAMES_PER_CHUNK * 2 * sizeof(int16_t));
    if (!inb || !outb) { err = ESP_ERR_NO_MEM; goto out; }

    // --- I2S-канал существует только на время воспроизведения ---
    i2s_chan_config_t cc = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    cc.auto_clear = true;
    err = i2s_new_channel(&cc, &tx, NULL);
    if (err != ESP_OK) goto out;

    i2s_std_config_t sc = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(w.rate),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = AUDIO_PIN_BCLK,
            .ws = AUDIO_PIN_WS,
            .dout = AUDIO_PIN_DIN,
            .din = I2S_GPIO_UNUSED,
        },
    };
    err = i2s_channel_init_std_mode(tx, &sc);
    if (err != ESP_OK) goto out;
    err = i2s_channel_enable(tx);
    if (err != ESP_OK) goto out;

    // --- включение без щелчка: сначала такт и тишина, потом SD=1, потом тишина ---
    write_silence(tx, w.rate, AUDIO_PREROLL_MS);
    gpio_set_level(AUDIO_PIN_SD, 1);
    amp_on = true;
    write_silence(tx, w.rate, AUDIO_WAKE_MS);

    int64_t remaining = (w.data_len == 0 || w.data_len == 0xFFFFFFFFu) ? INT64_MAX : (int64_t)w.data_len;
    while (!s_stop && remaining > 0) {
        size_t want = AUDIO_FRAMES_PER_CHUNK * frame_in;
        if ((int64_t)want > remaining) want = (size_t)remaining;
        size_t got;
        size_t frames_override = 0;
        if (w.adpcm) {
            size_t rb = w.block_align;
            if ((int64_t)rb > remaining) rb = (size_t)remaining;
            size_t r = fread(blk, 1, rb, f);
            if (r < 4u * w.channels) break;
            frames_override = ima_decode_block(blk, r, w.channels, (int16_t *)inb);
            got = frames_override * frame_in;
            if (remaining != INT64_MAX) remaining -= (int64_t)r;
        } else if (tone) {
            got = want & ~(size_t)1;
            int16_t *t = (int16_t *)inb;
            for (size_t k = 0; k < got / 2; k++) {
                t[k] = (int16_t)(12000.0f * sinf(phase));
                phase += 6.2831853f * (float)s_tone_hz / 16000.0f;
                if (phase > 6.2831853f) phase -= 6.2831853f;
            }
        } else {
            got = fread(inb, 1, want, f);
        }
        if (got < frame_in) break;                                   // конец файла
        size_t frames = w.adpcm ? frames_override : got / frame_in;
        if (!w.adpcm && remaining != INT64_MAX) remaining -= (int64_t)got;

        const uint32_t vol = s_volume > 100 ? 100 : s_volume;
        const int32_t gain = (int32_t)(vol * vol * 32768u / 10000u);  // Q15, 0..32768

        for (size_t i = 0; i < frames; i++) {
            const uint8_t *s = inb + i * frame_in;
            const size_t bps = w.bits / 8;
            int32_t l = read_sample(s, w.bits, w.is_float);
            int32_t r = (w.channels == 2) ? read_sample(s + bps, w.bits, w.is_float) : l;
            outb[2 * i] = (int16_t)((l * gain) >> 15);
            outb[2 * i + 1] = (int16_t)((r * gain) >> 15);
        }
        size_t wr = 0;
        err = i2s_channel_write(tx, outb, frames * 4, &wr, pdMS_TO_TICKS(1000));
        if (err != ESP_OK) break;
    }

    write_silence(tx, w.rate, AUDIO_TAIL_MS);

out:
    if (amp_on) gpio_set_level(AUDIO_PIN_SD, 0);          // усилитель в shutdown
    if (tx) {
        i2s_channel_disable(tx);
        i2s_del_channel(tx);                               // освобождаем DMA и тактирование
    }
    free(inb);
    free(blk);
    free(outb);
    if (f) fclose(f);
#if CONFIG_PM_ENABLE
    if (s_lock_nols) esp_pm_lock_release(s_lock_nols);
    if (s_lock_apb) esp_pm_lock_release(s_lock_apb);
#endif
    return err;
}

static void audio_task(void *arg)
{
    s_last_err = play_internal(s_is_tone ? NULL : s_path);
    ESP_LOGI(TAG, "finished: %s", esp_err_to_name(s_last_err));
    s_playing = false;
    vTaskDelete(NULL);
}

// ---------------------------------------------------------------------------
esp_err_t svc_audio_play_file(const char *path)
{
    if (!path || strlen(path) >= sizeof(s_path)) return ESP_ERR_INVALID_ARG;

    svc_audio_stop();
    audio_gpio_init_once();

    if (strncmp(path, SD_MOUNT_POINT, strlen(SD_MOUNT_POINT)) == 0) {
        esp_err_t e = sd_card_mount();
        if (e != ESP_OK) return e;
    }

    snprintf(s_path, sizeof(s_path), "%s", path);
    s_is_tone = false;
    s_stop = false;
    s_last_err = ESP_OK;
    s_playing = true;
    if (xTaskCreate(audio_task, "audio", AUDIO_TASK_STACK, NULL, AUDIO_TASK_PRIO, NULL) != pdPASS) {
        s_playing = false;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t svc_audio_play_tone(uint16_t hz, uint16_t ms)
{
    svc_audio_stop();
    audio_gpio_init_once();
    s_tone_hz = hz ? hz : 1000;
    s_tone_ms = ms ? ms : 1000;
    s_is_tone = true;
    s_stop = false;
    s_last_err = ESP_OK;
    s_playing = true;
    if (xTaskCreate(audio_task, "audio", AUDIO_TASK_STACK, NULL, AUDIO_TASK_PRIO, NULL) != pdPASS) {
        s_playing = false;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

void svc_audio_stop(void)
{
    if (!s_playing) return;
    s_stop = true;
    for (int i = 0; i < 60 && s_playing; i++) vTaskDelay(pdMS_TO_TICKS(10));
}

bool svc_audio_is_playing(void) { return s_playing; }
esp_err_t svc_audio_last_error(void) { return s_last_err; }
const char *svc_audio_last_info(void) { return s_info; }
void svc_audio_set_volume(uint8_t percent) { s_volume = percent > 100 ? 100 : percent; }
uint8_t svc_audio_get_volume(void) { return s_volume; }