#ifndef SOFT_I2C_SLAVE_H
#define SOFT_I2C_SLAVE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * ATtiny13A 软件 I2C 从机（无 TWI/USI），PORTB open-drain SDA。
 *
 * 引脚：用编译命令覆盖（推荐），勿依赖「包含本头前 #define」——
 * soft_i2c_slave.c 会自己 include 本头，那种写法无效。
 *   -DSOFT_I2C_SDA_BIT=n -DSOFT_I2C_SCL_BIT=m
 * 或固件工程 `-include board_pins.h`（见 firmware/attiny13a）。
 * 默认 SDA=PB0、SCL=PB1。
 *
 * 回调：写字节 / 读字节 / STOP（lite 在 STOP 后才 flush 写缓冲）。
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
