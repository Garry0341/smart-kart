#include "calibration.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"

static const char *TAG = "calib";

static pedal_calib_t s_calib = {
    CALIB_THROTTLE_MIN_MV_DEFAULT, CALIB_THROTTLE_MAX_MV_DEFAULT,
    CALIB_BRAKE_MIN_MV_DEFAULT, CALIB_BRAKE_MAX_MV_DEFAULT,
};

#define NVS_NAMESPACE "pedal_ecu"
#define NVS_KEY_CALIB "calib"

static bool calib_valid_range(uint16_t mv)
{
    return (mv >= CALIB_VALID_MIN_MV) && (mv <= CALIB_VALID_MAX_MV);
}

esp_err_t calibration_init(void)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle);
    if (err == ESP_OK) {
        size_t len = sizeof(s_calib);
        err = nvs_get_blob(handle, NVS_KEY_CALIB, &s_calib, &len);
        nvs_close(handle);
        if (err == ESP_OK && len == sizeof(s_calib)) {
            ESP_LOGI(TAG, "calib from NVS: thr %u-%u mV, brk %u-%u mV",
                     s_calib.throttle_min_mv, s_calib.throttle_max_mv,
                     s_calib.brake_min_mv, s_calib.brake_max_mv);
            return ESP_OK;
        }
    }
    ESP_LOGW(TAG, "no valid calib in NVS, using factory defaults");
    return ESP_OK;
}

esp_err_t calibration_save(void)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_blob(handle, NVS_KEY_CALIB, &s_calib, sizeof(s_calib));
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    ESP_LOGI(TAG, "calib saved to NVS: thr %u-%u mV, brk %u-%u mV",
             s_calib.throttle_min_mv, s_calib.throttle_max_mv,
             s_calib.brake_min_mv, s_calib.brake_max_mv);
    return err;
}

const pedal_calib_t *calibration_get(void)
{
    return &s_calib;
}

bool calibration_set_throttle_min(uint16_t mv, uint8_t *err)
{
    *err = 0;
    if (!calib_valid_range(mv)) { *err = 1; return false; }
    if (mv >= s_calib.throttle_max_mv) { *err = 2; return false; }
    s_calib.throttle_min_mv = mv;
    return true;
}

bool calibration_set_throttle_max(uint16_t mv, uint8_t *err)
{
    *err = 0;
    if (!calib_valid_range(mv)) { *err = 1; return false; }
    if (mv <= s_calib.throttle_min_mv) { *err = 2; return false; }
    s_calib.throttle_max_mv = mv;
    return true;
}

bool calibration_set_brake_min(uint16_t mv, uint8_t *err)
{
    *err = 0;
    if (!calib_valid_range(mv)) { *err = 1; return false; }
    if (mv >= s_calib.brake_max_mv) { *err = 2; return false; }
    s_calib.brake_min_mv = mv;
    return true;
}

bool calibration_set_brake_max(uint16_t mv, uint8_t *err)
{
    *err = 0;
    if (!calib_valid_range(mv)) { *err = 1; return false; }
    if (mv <= s_calib.brake_min_mv) { *err = 2; return false; }
    s_calib.brake_max_mv = mv;
    return true;
}

void calibration_factory_reset(void)
{
    s_calib.throttle_min_mv = CALIB_THROTTLE_MIN_MV_DEFAULT;
    s_calib.throttle_max_mv = CALIB_THROTTLE_MAX_MV_DEFAULT;
    s_calib.brake_min_mv = CALIB_BRAKE_MIN_MV_DEFAULT;
    s_calib.brake_max_mv = CALIB_BRAKE_MAX_MV_DEFAULT;
}

bool calibration_is_overrange_throttle(uint16_t mv)
{
    int min = s_calib.throttle_min_mv;
    int max = s_calib.throttle_max_mv;
    return (mv < (min - CALIB_OVERRANGE_TOLERANCE_MV)) ||
           (mv > (max + CALIB_OVERRANGE_TOLERANCE_MV));
}

bool calibration_is_overrange_brake(uint16_t mv)
{
    int min = s_calib.brake_min_mv;
    int max = s_calib.brake_max_mv;
    return (mv < (min - CALIB_OVERRANGE_TOLERANCE_MV)) ||
           (mv > (max + CALIB_OVERRANGE_TOLERANCE_MV));
}
