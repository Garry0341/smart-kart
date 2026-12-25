#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ================= 校准参数 (单位 mV) ================= */

/* 出厂默认：油门/刹车 0.8V ~ 2.8V
 * (最低电压实测后通过 CAN 校准指令覆盖，见 README) */
#define CALIB_THROTTLE_MIN_MV_DEFAULT  800
#define CALIB_THROTTLE_MAX_MV_DEFAULT  2800
#define CALIB_BRAKE_MIN_MV_DEFAULT     800
#define CALIB_BRAKE_MAX_MV_DEFAULT     2800

/* ADC 合理范围 (mV)，校准指令校验用 */
#define CALIB_VALID_MIN_MV   100
#define CALIB_VALID_MAX_MV   3300

/* ADC 超范围判定容差 (mV)：V < min-200 或 V > max+200 视为传感器故障 */
#define CALIB_OVERRANGE_TOLERANCE_MV 200

typedef struct {
    uint16_t throttle_min_mv;
    uint16_t throttle_max_mv;
    uint16_t brake_min_mv;
    uint16_t brake_max_mv;
} pedal_calib_t;

/* 从 NVS 加载校准参数，无有效数据则用出厂默认 */
esp_err_t calibration_init(void);

/* 保存当前校准参数到 NVS (协议 0x21) */
esp_err_t calibration_save(void);

const pedal_calib_t *calibration_get(void);

/* 校准单点设置 (协议 0x20)。成功返回 true；
 * 失败时 *err: 1=电压超合理范围, 2=min>=max */
bool calibration_set_throttle_min(uint16_t mv, uint8_t *err);
bool calibration_set_throttle_max(uint16_t mv, uint8_t *err);
bool calibration_set_brake_min(uint16_t mv, uint8_t *err);
bool calibration_set_brake_max(uint16_t mv, uint8_t *err);

/* 恢复出厂默认并保存 (协议 0x23) */
void calibration_factory_reset(void);

/* 电压是否超出校准范围（传感器故障检测, 对应故障码 0x07） */
bool calibration_is_overrange_throttle(uint16_t mv);
bool calibration_is_overrange_brake(uint16_t mv);

#ifdef __cplusplus
}
#endif
