#include "drv_phtrz.h"
#include "adc_shared.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_rom_sys.h"

#define PHTRZ_ADC_UNIT     ADC_UNIT_1
#define PHTRZ_ADC_CHANNEL  ADC_CHANNEL_7      // IO8
#define PHTRZ_ADC_ATTEN    ADC_ATTEN_DB_12
#define PHTRZ_ADC_BITWIDTH ADC_BITWIDTH_12

// ★ POWER: делитель фоторезистора постоянно тянет ток (3.3 В / (R + R_LDR), обычно
// 100-300 мкА - это 1-3% бюджета при цели ~9 мА). Если верх делителя подключить к
// свободному GPIO, ток течёт только на время замера (~1 мс раз в несколько секунд).
//   -1  = делитель запитан от 3V3 постоянно (как сейчас)
//   >=0 = номер GPIO, питающего верх делителя
#define PHTRZ_PWR_GPIO      (-1)
#define PHTRZ_SETTLE_US     1000              // время установления делителя после включения
#define PHTRZ_SAMPLES       8                 // усреднение внутри одного замера

static const char *TAG = "DRV_PHT";

static adc_oneshot_unit_handle_t s_adc_handle = NULL;
static adc_cali_handle_t s_cali_handle = NULL;
static bool s_calibrated = false;
static bool s_initialized = false;

void drv_phtrz_init(void)
{
    if (s_initialized) {
        ESP_LOGW(TAG, "already initialized");
        return;
    }

    s_adc_handle = adc_shared_get_handle();
    if (s_adc_handle == NULL) {
        ESP_LOGE(TAG, "ADC1 not available");
        return;
    }

    adc_oneshot_chan_cfg_t chan_config = {
        .bitwidth = PHTRZ_ADC_BITWIDTH,
        .atten = PHTRZ_ADC_ATTEN,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(s_adc_handle, PHTRZ_ADC_CHANNEL, &chan_config));

    adc_cali_curve_fitting_config_t cali_config = {
        .unit_id = PHTRZ_ADC_UNIT,
        .chan = PHTRZ_ADC_CHANNEL,
        .atten = PHTRZ_ADC_ATTEN,
        .bitwidth = PHTRZ_ADC_BITWIDTH,
    };
    s_calibrated = (adc_cali_create_scheme_curve_fitting(&cali_config, &s_cali_handle) == ESP_OK);

#if PHTRZ_PWR_GPIO >= 0
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << PHTRZ_PWR_GPIO,
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&io);
    gpio_set_level(PHTRZ_PWR_GPIO, 0);
#endif

    s_initialized = true;
    ESP_LOGI(TAG, "Photoresistor ADC initialized on channel %d (supply gating: %s)", PHTRZ_ADC_CHANNEL,
             PHTRZ_PWR_GPIO >= 0 ? "GPIO" : "off");
}

bool drv_phtrz_get_data(int *value)
{
    if (!s_initialized) {
        ESP_LOGW(TAG, "not initialized - call drv_phtrz_init() first");
        return false;
    }

#if PHTRZ_PWR_GPIO >= 0
    gpio_set_level(PHTRZ_PWR_GPIO, 1);
    esp_rom_delay_us(PHTRZ_SETTLE_US);
#endif

    int sum = 0, n = 0;
    for (int i = 0; i < PHTRZ_SAMPLES; i++) {
        int raw = 0;
        if (adc_oneshot_read(s_adc_handle, PHTRZ_ADC_CHANNEL, &raw) == ESP_OK) {
            sum += raw;
            n++;
        }
    }

#if PHTRZ_PWR_GPIO >= 0
    gpio_set_level(PHTRZ_PWR_GPIO, 0);
#endif

    if (n == 0) {
        ESP_LOGW(TAG, "adc_oneshot_read failed");
        return false;
    }

    int adc_raw = sum / n;
    int mv = adc_raw;                       // без калибровки отдаём сырые отсчёты
    if (s_calibrated) {
        adc_cali_raw_to_voltage(s_cali_handle, adc_raw, &mv);
    }

    // ★ Было ESP_LOGI на каждый замер: лог шёл в UART и в BLE-поток. Теперь DEBUG.
    ESP_LOGD(TAG, "raw=%d, voltage=%d mV", adc_raw, mv);
    *value = mv;                            // мВ; svc_auto_brightness калиброван под мВ
    return true;
}