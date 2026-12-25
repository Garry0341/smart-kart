#pragma once
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 节点地址 (协议 1.2 节) */
#define CAN_ID_PEDAL   0x04   /* 本节点：踏板ECU */
#define CAN_ID_STEER   0x03
#define CAN_ID_GATEWAY 0x05

/* 心跳运行状态 (协议 2.1 节) */
#define HB_STATE_INIT           0x00
#define HB_STATE_OPERATIONAL    0x01
#define HB_STATE_PRE_OP         0x02
#define HB_STATE_STOP           0x03

/* PDO 标志位 (协议 3.1 节 Byte2) */
#define FLAG_BRAKE_SWITCH   (1 << 0)  /* bit0: 刹车开关(1=踩下) */
#define FLAG_THROTTLE_ACT   (1 << 1)  /* bit1: 油门有效(开度>5%) */
#define FLAG_BRAKE_ACT      (1 << 2)  /* bit2: 刹车有效(开度>5%) */

/* 踏板状态 PDO (3.1节): ID 0x04, DLC 4, 50Hz
 * [油门%, 刹车%, 标志位, CRC8] */
typedef struct {
    uint8_t throttle_pct;
    uint8_t brake_pct;
    uint8_t flags;
} pedal_pdo_t;

/* 组装 PDO 帧 (带 CRC8) */
void protocol_build_pdo(uint8_t buf[4], const pedal_pdo_t *pdo);

/* 组装心跳帧 (2.1节): ID 0x04, DLC 2, [state, mode] */
void protocol_build_heartbeat(uint8_t buf[2], uint8_t state);

/* 处理校准指令 (5.2节: 0x20~0x23)。
 * data/dlc 为收到的帧内容；cur_throttle_mv/cur_brake_mv 为当前采样电压。
 * 若需要回复，返回 true，buf 为响应帧内容，*resp_dlc 为响应 DLC。 */
bool protocol_handle_calib_cmd(const uint8_t *data, uint8_t dlc,
                               uint16_t cur_throttle_mv, uint16_t cur_brake_mv,
                               uint8_t *buf, uint8_t *resp_dlc);

#ifdef __cplusplus
}
#endif
