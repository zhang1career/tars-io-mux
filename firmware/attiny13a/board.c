#include "board.h"
#include "tnb_protocol.h"
#include "tnb_slave_lite.h"

#include <avr/io.h>
#include <avr/eeprom.h>

#define MUX_A0_MASK (1U << 2) /* PB2 */
#define MUX_A1_MASK (1U << 3) /* PB3 */
#define MUX_A2_MASK (1U << 4) /* PB4 */

static uint8_t s_mux_ch;

void Board_Init(void)
{
  /* A0/A1/A2 推挽输出；默认通道 0；EN 不驱动（硬件常使能） */
  DDRB |= (uint8_t)(MUX_A0_MASK | MUX_A1_MASK | MUX_A2_MASK);
  s_mux_ch = 0U;
  PORTB &= (uint8_t)~(MUX_A0_MASK | MUX_A1_MASK | MUX_A2_MASK);
}

uint8_t Board_GetBoardId(void)
{
  uint8_t id = eeprom_read_byte((const uint8_t *)TNB_EE_BOARD_ID);
  if (id == 0xFFU)
  {
    id = 0U;
  }
  return (uint8_t)(id & 0x1FU);
}

void Board_ReadUid(uint8_t out[12])
{
  (void)out; /* LITE: UID omitted (flash budget) */
}

void Board_MuxSet(uint8_t ch)
{
  uint8_t ddr;
  uint8_t out;
  uint8_t bits = 0U;

  s_mux_ch = ch;
  if ((ch & 1U) != 0U) { bits |= MUX_A0_MASK; }
  if ((ch & 2U) != 0U) { bits |= MUX_A1_MASK; }
  if ((ch & 4U) != 0U) { bits |= MUX_A2_MASK; }

  /* Touch only A0..A2 — never disturb I2C open-drain on PB0/PB1. */
  ddr = DDRB;
  ddr |= (uint8_t)(MUX_A0_MASK | MUX_A1_MASK | MUX_A2_MASK);
  DDRB = ddr;

  out = PORTB;
  out = (uint8_t)((out & (uint8_t)~(MUX_A0_MASK | MUX_A1_MASK | MUX_A2_MASK)) | bits);
  PORTB = out;
}

uint8_t Board_MuxGet(void)   { return s_mux_ch; }
uint8_t Board_MuxCount(void) { return BOARD_MUX_CH_MAX; }
uint16_t Board_ProductId(void) { return TNB_PRODUCT_IO_MUX_HV; }
uint16_t Board_FwVer(void)     { return BOARD_FW_VER; }
