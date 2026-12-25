#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/twai.h"
#include "driver/gpio.h"
#include "nvs_flash.h"
#include "esp_log.h"

#include "adc_reader.h"
#include "calibration.h"
#include "protocol.h"

static const char *TAG = "pedal_ecu";

/* ================= 引脚定义 ================= */
#define PIN_THROTTLE_ADC   GPIO_NUM_0   /* ADC1_CH0  油门踏板信号 */
#define PIN_BRAKE_ADC      GPIO_NUM_1   /* ADC1_CH1  刹车踏板信号 */
#define PIN_TWAI_TX        GPIO_NUM_6   /* -> SN65HVD230 TXD */
#define PIN_TWAI_RX        GPIO_NUM_7   /* <- SN65HVD230 RXD */
#define PIN_TWAI_STBY      GPIO_NUM_10  /* SN65HVD230 STBY, 拉低使能 */

/* ================= 周期 ================= */
#define PDO_PERIOD_MS      20     /* 50Hz 踏板状态帧 */
#define HB_PERIOD_MS       500    /* 心跳 <=500ms */

static volatile uint8_t s_hb_state = HB_STATE_OPERATIONAL;
static volatile uint16_t s_throttle_mv = 0;   /* 供校准指令读取当前电压 */
static volatile uint16_t s_brake_mv = 0;

/* ---------------- CAN 发送 ---------------- */
static void send_frame(uint32_t id, const uint8_t *data, uint8_t dlc)
{
    twai_message_t msg = {
        .identifier = id,
        .data_length_code = dlc,
        .extd = 0,        /* 标准帧 11-bit */
        .rtr = 0,
    };
    for (int i = 0; i < dlc; i++) {
        msg.data[i] = data[i];
    }
    esp_err_t err = twai_transmit(&msg, pdMS_TO_TICKS(10));
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "CAN TX fail (id=0x%02x, err=%d)", (unsigned)id, err);
    }
}

/* 电压 -> 开度 0~100% */
static uint8_t calc_pct(uint16_t mv, uint16_t min_mv, uint16_t max_mv)
{
    if (max_mv <= min_mv) {
        return 0;
    }
    if (mv <= min_mv) {
        return 0;
    }
    if (mv >= max_mv) {
        return 100;
    }
    return (uint8_t)(((uint32_t)(mv - min_mv) * 100) / (max_mv - min_mv));
}

/* ---------------- 50Hz PDO 任务 ---------------- */
static void pdo_task(void *arg)
{
    TickType_t last_wake = xTaskGetTickCount();
    for (;;) {
        uint16_t thr_mv = 0, brk_mv = 0;
        adc_reader_read_mv(&thr_mv, &brk_mv);
        s_throttle_mv = thr_mv;
        s_brake_mv = brk_mv;

        const pedal_calib_t *c = calibration_get();

        /* ADC 超范围 -> 故障锁止 (故障码 0x07)，开度强制 0 */
        bool thr_over = calibration_is_overrange_throttle(thr_mv);
        bool brk_over = calibration_is_overrange_brake(brk_mv);
        if (thr_over || brk_over) {
            s_hb_state = HB_STATE_STOP;
            ESP_LOGW(TAG, "ADC overrange: thr=%umV brk=%umV", thr_mv, brk_mv);
        } else {
            s_hb_state = HB_STATE_OPERATIONAL;
        }

        uint8_t thr_pct = thr_over ? 0 : calc_pct(thr_mv, c->throttle_min_mv, c->throttle_max_mv);
        uint8_t brk_pct = brk_over ? 0 : calc_pct(brk_mv, c->brake_min_mv, c->brake_max_mv);

        pedal_pdo_t pdo = {
            .throttle_pct = thr_pct,
            .brake_pct = brk_pct,
            .flags = 0,
        };
        /* 无物理刹车开关，bit0 由开度推断 (开度>5% 视为踩下) */
        if (brk_pct > 5) {
            pdo.flags |= FLAG_BRAKE_SWITCH;
        }
        if (thr_pct > 5) {
            pdo.flags |= FLAG_THROTTLE_ACT;
        }
        if (brk_pct > 5) {
            pdo.flags |= FLAG_BRAKE_ACT;
        }

        uint8_t buf[4];
        protocol_build_pdo(buf, &pdo);
        send_frame(CAN_ID_PEDAL, buf, 4);

        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(PDO_PERIOD_MS));
    }
}

/* ---------------- 心跳任务 (2Hz) ---------------- */
static void hb_task(void *arg)
{
    TickType_t last_wake = xTaskGetTickCount();
    uint8_t buf[2];
    for (;;) {
        protocol_build_heartbeat(buf, s_hb_state);
        send_frame(CAN_ID_PEDAL, buf, 2);
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(HB_PERIOD_MS));
    }
}

/* ---------------- CAN 接收任务：处理校准指令 ---------------- */
static void rx_task(void *arg)
{
    for (;;) {
        twai_message_t msg;
        if (twai_receive(&msg, pdMS_TO_TICKS(100)) != ESP_OK) {
            continue;
        }
        if (msg.extd || msg.rtr) {
            continue;
        }
        if (msg.identifier != CAN_ID_PEDAL) {
            continue;   /* 只处理发往本节点 (0x04) 的帧 */
        }
        uint8_t resp[8];
        uint8_t resp_dlc = 0;
        if (protocol_handle_calib_cmd(msg.data, msg.data_length_code,
                                      s_throttle_mv, s_brake_mv,
                                      resp, &resp_dlc)) {
            send_frame(CAN_ID_PEDAL, resp, resp_dlc);
        }
    }
}

/* ---------------- TWAI 事件任务：bus-off 恢复 ---------------- */
static void twai_event_task(void *arg)
{
    for (;;) {
        uint32_t alerts;
        if (twai_read_alerts(&alerts, pdMS_TO_TICKS(1000)) != ESP_OK) {
            continue;
        }
        if (alerts & TWAI_ALERT_BUS_OFF) {
            ESP_LOGW(TAG, "CAN bus-off, initiating recovery");
            twai_initiate_recovery();
        }
        if (alerts & TWAI_ALERT_ABOVE_ERR_WARN) {
            ESP_LOGW(TAG, "CAN error-warning threshold reached");
        }
    }
}

void app_main(void)
{
    /* NVS (校准参数存储) */
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    calibration_init();
    ESP_ERROR_CHECK(adc_reader_init());

    /* SN65HVD230 STBY 拉低使能 */
    gpio_config_t stby_cfg = {
        .pin_bit_mask = 1ULL << PIN_TWAI_STBY,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&stby_cfg);
    gpio_set_level(PIN_TWAI_STBY, 0);

    /* TWAI: CAN 2.0B 标准帧 @ 500kbps */
    twai_general_config_t gcfg = TWAI_GENERAL_CONFIG_DEFAULT(PIN_TWAI_TX, PIN_TWAI_RX, TWAI_MODE_NORMAL);
    gcfg.tx_queue_len = 8;
    gcfg.rx_queue_len = 16;
    twai_timing_config_t tcfg = TWAI_TIMING_CONFIG_500KBITS();
    twai_filter_config_t fcfg = TWAI_FILTER_CONFIG_ACCEPT_ALL(); /* 软件过滤 ID */
    ESP_ERROR_CHECK(twai_driver_install(&gcfg, &tcfg, &fcfg));
    ESP_ERROR_CHECK(twai_start());
    twai_reconfigure_alerts(TWAI_ALERT_BUS_OFF | TWAI_ALERT_ABOVE_ERR_WARN, NULL);

    ESP_LOGI(TAG, "pedal ECU ready: CAN ID 0x04 @500kbps, PDO 50Hz, HB 2Hz");

    xTaskCreate(pdo_task, "pdo", 3072, NULL, 6, NULL);
    xTaskCreate(hb_task, "hb", 2048, NULL, 4, NULL);
    xTaskCreate(rx_task, "rx", 3072, NULL, 5, NULL);
    xTaskCreate(twai_event_task, "twai_evt", 2048, NULL, 3, NULL);
}
