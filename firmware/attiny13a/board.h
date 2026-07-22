#ifndef BOARD_H
#define BOARD_H

#include <stdint.h>
#include "board_pins.h"

/* tars-io-mux PCB .a — ATtiny13A + ADG1408. Pin map: board_pins.h */

#define BOARD_MUX_CH_MAX  8U
/* 1.1: LITE mux/health/CAP; MUX_LOSS I²C RO not fitted (flash budget). */
#define BOARD_FW_VER      ((uint16_t)0x0101U)

void Board_Init(void);

#endif /* BOARD_H */
