#include "protocol.h"
#include "crc8.h"
#include "calibration.h"
#include "esp_log.h"

static const char *TAG = "proto";

void protocol_build_pdo(uint8_t buf[4], const pedal_pdo_t *pdo)
{
    buf[0] = pdo->throttle_pct;
    buf[1] = pdo->brake_pct;
    buf[2] = pdo->flags;
    buf[3] = crc8_compute(buf, 3);
}

void protocol_build_heartbeat(uint8_t buf[2], uint8_t state)
{
    buf[0] = state;
    buf[1] = 0x00;   /* 模式字段仅 0x05 网关有效 */
}

bool protocol_handle_calib_cmd(const uint8_t *data, uint8_t dlc,
                               uint16_t cur_throttle_mv, uint16_t cur_brake_mv,
                               uint8_t *buf, uint8_t *resp_dlc)
{
    if (dlc < 2) {
        return false;
    }
    uint8_t cmd = data[0];
    uint8_t arg = data[1];
    uint8_t err = 0;

    switch (cmd) {

    case 0x20: {   /* 5.2.1 校准单点 */
        if (arg > 0x03) {
            return false;
        }
        uint16_t mv = (arg <= 0x01) ? cur_throttle_mv : cur_brake_mv;
        bool ok = false;
        switch (arg) {
        case 0x00: ok = calibration_set_throttle_min(mv, &err); break;
        case 0x01: ok = calibration_set_throttle_max(mv, &err); break;
        case 0x02: ok = calibration_set_brake_min(mv, &err);    break;
        case 0x03: ok = calibration_set_brake_max(mv, &err);    break;
        }
        ESP_LOGI(TAG, "calib 0x20 type=%u mv=%u ok=%d err=%u", arg, mv, ok, err);
        buf[0] = 0x20;
        buf[1] = ok ? 0x00 : err;   /* 0x00成功 0x01超范围 0x02 min>=max */
        *resp_dlc = 2;
        return true;
    }

    case 0x21: {   /* 5.2.2 保存校准参数 */
        esp_err_t e = calibration_save();
        buf[0] = 0x21;
        buf[1] = (e == ESP_OK) ? 0x00 : 0x01;
        *resp_dlc = 2;
        return true;
    }

    case 0x22: {   /* 5.2.3 查询校准参数 */
        const pedal_calib_t *c = calibration_get();
        uint16_t min_mv, max_mv;
        if (arg == 0x00) {
            min_mv = c->throttle_min_mv;
            max_mv = c->throttle_max_mv;
        } else if (arg == 0x01) {
            min_mv = c->brake_min_mv;
            max_mv = c->brake_max_mv;
        } else {
            return false;
        }
        buf[0] = 0x22;
        buf[1] = arg;
        buf[2] = min_mv & 0xFF;          /* uint16 小端 */
        buf[3] = (min_mv >> 8) & 0xFF;
        buf[4] = max_mv & 0xFF;
        buf[5] = (max_mv >> 8) & 0xFF;
        *resp_dlc = 6;
        return true;
    }

    case 0x23: {   /* 5.2.4 恢复出厂校准 */
        calibration_factory_reset();
        esp_err_t e = calibration_save();
        buf[0] = 0x23;
        buf[1] = (e == ESP_OK) ? 0x00 : 0x01;
        *resp_dlc = 2;
        return true;
    }

    default:
        return false;
    }
}
