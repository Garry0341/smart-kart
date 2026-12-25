#pragma once
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * CRC8, 卡丁车协议 v1.1
 * 参数: poly=0x2F, init=0xFF, MSB-first, 无反射, xorout=0x00
 * 覆盖: PDO 帧 Byte0~Byte2
 *
 * 注意: 协议文档示例 (50,30,0x03 -> 0x7A) 标注"(示例)"，为占位值，
 * 按上述参数实际计算结果为 0x83。两端(踏板ECU/网关)使用相同实现即可互通。
 */
uint8_t crc8_compute(const uint8_t *data, size_t len);

#ifdef __cplusplus
}
#endif
