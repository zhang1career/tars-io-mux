#ifndef BOARD_H
#define BOARD_H

#include <stdint.h>

/* tars-io-mux PCB .a — ATtiny13A + ADG1408
 *
 * 引脚（与 ISP 复用关系见 README）：
 *   PB0 = I2C_SDA (MOSI)
 *   PB1 = I2C_SCL (MISO)
 *   PB2 = MUX_A0  (SCK)
 *   PB3 = MUX_A1
 *   PB4 = MUX_A2
 *   PB5 = ~RESET（不作 GPIO；MUX_EN 硬件常使能）
 */

#define BOARD_MUX_CH_MAX  8U
#define BOARD_FW_VER      ((uint16_t)0x0101U) /* 1.1：MUX_LOSS RO */

void Board_Init(void);

#endif /* BOARD_H */
