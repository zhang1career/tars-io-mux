#ifndef IOMUX_NODE_H
#define IOMUX_NODE_H

#include <stdint.h>
#include "main.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 地址匹配类型（由 I2C glue 传入） */
typedef enum {
  IOMUX_MATCH_PRIMARY = 0, /* 命中主地址（首选/分配） */
  IOMUX_MATCH_ARP     = 1, /* 命中 ARP 枚举地址 0x61 */
  IOMUX_MATCH_GENERAL = 2  /* General Call 0x00 */
} iomux_match_t;

/* 初始化协议引擎；hi2c 已由 Core 初始化完成 */
void     IomuxNode_Init(I2C_HandleTypeDef *hi2c);

/* 主循环周期任务：更新 uptime/健康采样/心跳/告警评估。建议 ~100ms 调用一次。 */
void     IomuxNode_Task(void);

/* 当前主地址（7-bit） */
uint8_t  IomuxNode_PrimaryAddr(void);

/* 是否已被 master 通过 ARP 解析（AR=1） */
uint8_t  IomuxNode_IsResolved(void);

/* ---- 供 I2C 传输 glue 调用的事务回调 ---- */

/* 一次写事务结束：kind=地址类型，data/len=收到的字节（首字节为寄存器指针/命令） */
void     IomuxNode_OnWrite(iomux_match_t kind, const uint8_t *data, uint16_t len);

/* master 发起读：填充 buf（容量 cap），返回应答字节数（0 表示应 NACK） */
uint16_t IomuxNode_OnRead(iomux_match_t kind, uint8_t *buf, uint16_t cap);

/* 请求重新配置 I2C 从地址（主地址 + 是否使能 ARP 地址）。由引擎在地址变化时调用。 */
void     IomuxNode_ApplyI2cAddress(void);

#ifdef __cplusplus
}
#endif

#endif /* IOMUX_NODE_H */
