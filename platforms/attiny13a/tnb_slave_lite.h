#ifndef TNB_SLAVE_LITE_H
#define TNB_SLAVE_LITE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * TNB lite 从机引擎（面向 ATtiny13A 级资源）。
 *
 * 实现：身份 + PROFILE_LITE + 健康最小集 + MUX_CH/MUX_EN + 单条 CAP(MUX)。
 * MUX_LOSS/UID 读返回 0（Flash 预算）；不实现 ARP；不支持 I²C 写标定。
 *
 * 板级必须提供下列符号（在 board.c）：
 */
uint8_t Board_GetBoardId(void);
void    Board_ReadUid(uint8_t out[12]);
void    Board_MuxSet(uint8_t ch);   /* ch 已校验 0..mux_count-1 */
uint8_t Board_MuxGet(void);
uint8_t Board_MuxCount(void);       /* 例如 8 */
uint16_t Board_ProductId(void);
uint16_t Board_FwVer(void);

void TnbLite_Init(void);
void TnbLite_OnWriteByte(uint8_t b);
uint8_t TnbLite_OnReadByte(void);
void TnbLite_OnStop(void);

/* 空闲时调用：约每 1s 累加 uptime、heartbeat++ */
void TnbLite_Tick1s(void);

uint8_t TnbLite_Addr(void);

#ifdef __cplusplus
}
#endif

#endif /* TNB_SLAVE_LITE_H */
