#include "adc_reader.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_check.h"
#include "esp_log.h"

static const char *TAG = "adc";

#define ADC_UNIT           ADC_UNIT_1
#define ADC_THROTTLE_CH    ADC_CHANNEL_0   /* GPIO0 */
#define ADC_BRAKE_CH       ADC_CHANNEL_1   /* GPIO1 */
#define ADC_ATTEN          ADC_ATTEN_DB_12 /* 0~3.1V, C3 推荐衰减 */
#define ADC_BITWIDTH       ADC_BITWIDTH_12
#define ADC_SAMPLES        16

static adc_oneshot_unit_handle_t s_adc_handle;
static adc_cali_handle_t s_cali_handle;
static bool s_cali_ok = false;

esp_err_t adc_reader_init(void)
{
    adc_oneshot_unit_init_cfg_t init_cfg = {
        .unit_id = ADC_UNIT,
        .ulp_mode = ADC_ULP_MODE_DISABLE,
    };
    ESP_RETURN_ON_ERROR(adc_oneshot_new_unit(&init_cfg, &s_adc_handle), TAG, "new unit");

    adc_oneshot_chan_cfg_t chan_cfg = {
        .atten = ADC_ATTEN,
        .bitwidth = ADC_BITWIDTH,
    };
    ESP_RETURN_ON_ERROR(adc_oneshot_config_channel(s_adc_handle, ADC_THROTTLE_CH, &chan_cfg), TAG, "cfg throttle");
    ESP_RETURN_ON_ERROR(adc_oneshot_config_channel(s_adc_handle, ADC_BRAKE_CH, &chan_cfg), TAG, "cfg brake");

    adc_cali_curve_fitting_config_t cali_cfg = {
        .unit_id = ADC_UNIT,
        .chan = ADC_THROTTLE_CH,
        .atten = ADC_ATTEN,
        .bitwidth = ADC_BITWIDTH,
    };
    if (adc_cali_create_scheme_curve_fitting(&cali_cfg, &s_cali_handle) == ESP_OK) {
        s_cali_ok = true;
        ESP_LOGI(TAG, "ADC calibration (curve fitting) ready");
    } else {
        /* 兜底：eFuse 校准数据不可用时用线性近似 */
        ESP_LOGW(TAG, "curve fitting unavailable, using linear approx (3100mV/4095)");
    }
    return ESP_OK;
}

static esp_err_t read_channel(int ch, uint16_t *mv)
{
    int raw = 0;
    int64_t sum = 0;
    for (int i = 0; i < ADC_SAMPLES; i++) {
        esp_err_t err = adc_oneshot_read(s_adc_handle, ch, &raw);
        if (err != ESP_OK) {
            return err;
        }
        sum += raw;
    }
    int avg = (int)(sum / ADC_SAMPLES);
    if (s_cali_ok) {
        int v = 0;
        adc_cali_raw_to_voltage(s_cali_handle, avg, &v);
        *mv = (uint16_t)v;
    } else {
        *mv = (uint16_t)(((uint32_t)avg * 3100) / 4095);
    }
    return ESP_OK;
}

esp_err_t adc_reader_read_mv(uint16_t *throttle_mv, uint16_t *brake_mv)
{
    esp_err_t e1 = read_channel(ADC_THROTTLE_CH, throttle_mv);
    esp_err_t e2 = read_channel(ADC_BRAKE_CH, brake_mv);
    return (e1 != ESP_OK) ? e1 : e2;
}
