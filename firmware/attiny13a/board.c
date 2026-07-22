#include "board.h"
#include "tnb_protocol.h"
#include "tnb_slave_lite.h"

#include <avr/io.h>
#include <avr/eeprom.h>

static uint8_t s_mux_ch;

void Board_Init(void)
{
  /* A0/A1/A2 推挽；默认 ch0。勿碰 I²C 脚（open-drain，由 soft_i2c 管理）。 */
  DDRB |= BOARD_MUX_ALL_MASK;
  s_mux_ch = 0U;
  PORTB &= (uint8_t)~BOARD_MUX_ALL_MASK;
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
  (void)out; /* LITE: UID not exposed over I²C (flash budget) */
}

void Board_MuxSet(uint8_t ch)
{
  uint8_t bits = 0U;

  s_mux_ch = ch;
  if ((ch & 1U) != 0U) { bits |= BOARD_MUX_A0_MASK; }
  if ((ch & 2U) != 0U) { bits |= BOARD_MUX_A1_MASK; }
  if ((ch & 4U) != 0U) { bits |= BOARD_MUX_A2_MASK; }

  /* DDR already set in Board_Init; RMW PORTB only (preserve I²C OD pins). */
  PORTB = (uint8_t)((PORTB & (uint8_t)~BOARD_MUX_ALL_MASK) | bits);
}

uint8_t Board_MuxGet(void)   { return s_mux_ch; }
uint8_t Board_MuxCount(void) { return BOARD_MUX_CH_MAX; }
uint16_t Board_ProductId(void) { return TNB_PRODUCT_IO_MUX_HV; }
uint16_t Board_FwVer(void)     { return BOARD_FW_VER; }
