#ifndef IOMUX_CAPS_H
#define IOMUX_CAPS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* 能力描述符数量 */
uint8_t IomuxCaps_Count(void);

/*
 * 序列化第 index 个能力描述符（tnb_cap_desc_t + name）到 buf。
 * 返回写入的字节数；index 越界或缓冲不足返回 0。
 */
uint8_t IomuxCaps_GetDesc(uint8_t index, uint8_t *buf, uint8_t buf_size);

/* 构造 16 字节 UDID（MSB 优先，用于 ARP 仲裁） */
void    IomuxCaps_BuildUdid(uint8_t udid[16]);

#ifdef __cplusplus
}
#endif

#endif /* IOMUX_CAPS_H */
