#pragma once
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ADC 初始化：GPIO0=油门(ADC1_CH0), GPIO1=刹车(ADC1_CH1)
 * 11dB 衰减, 12bit, 量程约 0~3.1V, eFuse 曲线拟合校准 */
esp_err_t adc_reader_init(void);

/* 读取油门/刹车电压(mV)，每个通道采样 16 次取平均 */
esp_err_t adc_reader_read_mv(uint16_t *throttle_mv, uint16_t *brake_mv);

#ifdef __cplusplus
}
#endif
