#ifndef BOARD_PINS_H
#define BOARD_PINS_H

/*
 * PCB .a pin map — forced into every TU via Makefile `-include board_pins.h`
 * so soft_i2c_slave.c sees SOFT_I2C_* (header-only override before include
 * does not work: the .c includes its own header).
 *
 * Override at build time, e.g.:
 *   make CFLAGS_EXTRA='-DSOFT_I2C_SDA_BIT=3 -DSOFT_I2C_SCL_BIT=4'
 * Mux bits must not collide with I2C bits. PB0/PB1 free for AIN only if
 * I2C+mux are remapped and the product drops a mux select line (5 GPIOs
 * total with RESET retained).
 *
 *   PB0 SDA (MOSI)   PB1 SCL (MISO)   PB2 A0 (SCK)
 *   PB3 A1           PB4 A2           PB5 ~RESET
 */

#ifndef SOFT_I2C_SDA_BIT
#define SOFT_I2C_SDA_BIT 0
#endif
#ifndef SOFT_I2C_SCL_BIT
#define SOFT_I2C_SCL_BIT 1
#endif

#define BOARD_MUX_A0_BIT 2
#define BOARD_MUX_A1_BIT 3
#define BOARD_MUX_A2_BIT 4

#define BOARD_MUX_A0_MASK ((uint8_t)(1U << BOARD_MUX_A0_BIT))
#define BOARD_MUX_A1_MASK ((uint8_t)(1U << BOARD_MUX_A1_BIT))
#define BOARD_MUX_A2_MASK ((uint8_t)(1U << BOARD_MUX_A2_BIT))
#define BOARD_MUX_ALL_MASK \
  ((uint8_t)(BOARD_MUX_A0_MASK | BOARD_MUX_A1_MASK | BOARD_MUX_A2_MASK))

#define BOARD_CAP_COUNT 1U

/* Soft-I2C poll idle loops ≈ 1 s @ ~1.2 MHz / -Os (approximate). */
#ifndef BOARD_IDLE_LOOPS_1S
#define BOARD_IDLE_LOOPS_1S 600000UL
#endif

#endif /* BOARD_PINS_H */
