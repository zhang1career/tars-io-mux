#ifndef SOFT_I2C_SLAVE_H
#define SOFT_I2C_SLAVE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * ATtiny13A 软件 I2C 从机（无 TWI/USI）。
 *
 * 板级在包含本头文件前可覆盖：
 *   SOFT_I2C_SCL_BIT / SOFT_I2C_SDA_BIT（默认 PB1 / PB0）
 *
 * 回调由 tnb_slave_lite（或板级）注册：
 *   - 写：首字节起交给 OnWriteByte
 *   - 读：每次时钟前向 OnReadByte 取下一字节
 */

#ifndef SOFT_I2C_SCL_BIT
#define SOFT_I2C_SCL_BIT 1 /* PB1 */
#endif
#ifndef SOFT_I2C_SDA_BIT
#define SOFT_I2C_SDA_BIT 0 /* PB0 */
#endif

typedef void    (*soft_i2c_write_byte_fn)(uint8_t b);
typedef uint8_t (*soft_i2c_read_byte_fn)(void);
typedef void    (*soft_i2c_stop_fn)(void);

void SoftI2c_Init(uint8_t addr7,
                  soft_i2c_write_byte_fn on_write,
                  soft_i2c_read_byte_fn on_read,
                  soft_i2c_stop_fn on_stop);

/* 主循环高频调用：检测 START 并阻塞完成一笔事务（不拉伸 SCL） */
void SoftI2c_Poll(void);

#ifdef __cplusplus
}
#endif

#endif /* SOFT_I2C_SLAVE_H */
