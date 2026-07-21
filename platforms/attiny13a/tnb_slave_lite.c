#include "tnb_slave_lite.h"
#include "tnb_protocol.h"

#include <avr/pgmspace.h>

static uint8_t  s_addr;
static uint8_t  s_board_id;
static uint8_t  s_reg;
static uint8_t  s_have_reg;
static uint8_t  s_status;
static uint8_t  s_heartbeat;
static uint8_t  s_last_err;
static uint8_t  s_i2c_ok;
static uint8_t  s_cap_index;
static uint8_t  s_rd_ofs;

static const uint8_t s_cap_blob[] PROGMEM = {
  TNB_CAP_MUX, 0U, TNB_ACC_RW, 8U,
  TNB_REG_MUX_CH, 0U,
  0U, 0U,
  7U, 0U,
  TNB_UNIT_CHANNEL,
  4U,
  'm','u','x','8'
};

void TnbLite_Init(void)
{
  s_board_id = Board_GetBoardId();
  s_addr = TNB_ADDR_FROM_BOARD_ID(s_board_id);
  s_reg = 0U;
  s_have_reg = 0U;
  s_status = TNB_ST_READY;
  s_heartbeat = 0U;
  s_last_err = TNB_OK;
  s_i2c_ok = 0U;
  s_cap_index = 0U;
  s_rd_ofs = 0U;
}

uint8_t TnbLite_Addr(void) { return s_addr; }
void TnbLite_Tick1s(void) { s_heartbeat++; }

void TnbLite_OnWriteByte(uint8_t b)
{
  if (s_have_reg == 0U)
  {
    s_reg = b;
    s_have_reg = 1U;
    s_rd_ofs = 0U;
    return;
  }
  if (s_reg == TNB_REG_MUX_CH)
  {
    if (b < Board_MuxCount())
    {
      Board_MuxSet(b);
      s_last_err = TNB_OK;
      s_i2c_ok++;
    }
    else { s_last_err = TNB_ERR_PARAM; }
  }
  else if (s_reg == TNB_REG_CAP_INDEX) { s_cap_index = b; }
  s_reg++;
}

uint8_t TnbLite_OnReadByte(void)
{
  uint8_t v = 0U;
  uint8_t a = (uint8_t)(s_reg + s_rd_ofs);

  if (s_reg == TNB_REG_CAP_DESC)
  {
    if ((s_cap_index == 0U) && (s_rd_ofs < (uint8_t)sizeof(s_cap_blob)))
      v = pgm_read_byte(&s_cap_blob[s_rd_ofs]);
  }
  else if (a < 0x20U)
  {
    switch (a)
    {
      case 0U: v = TNB_PROTO_VER; break;
      case 1U: v = s_status; break;
      case 2U: v = (uint8_t)(TNB_VENDOR_TARS & 0xFFU); break;
      case 3U: v = (uint8_t)(TNB_VENDOR_TARS >> 8); break;
      case 4U: v = (uint8_t)(Board_ProductId() & 0xFFU); break;
      case 5U: v = (uint8_t)(Board_ProductId() >> 8); break;
      case 6U: v = (uint8_t)(Board_FwVer() & 0xFFU); break;
      case 7U: v = (uint8_t)(Board_FwVer() >> 8); break;
      case 8U: v = s_board_id; break;
      case 9U: v = s_addr; break;
      case 10U: v = 1U; break;
      case 11U: v = TNB_PROFILE_LITE; break;
      default: break;
    }
  }
  else if (a == 0x2AU) { v = s_heartbeat; }
  else if (a == 0x2BU) { v = s_last_err; }
  else if (a == 0x2CU) { v = s_i2c_ok; }
  else if (a == TNB_REG_MUX_CH) { v = Board_MuxGet(); }
  else if (a == TNB_REG_MUX_EN) { v = 1U; }

  s_rd_ofs++;
  return v;
}

void TnbLite_OnStop(void) { s_have_reg = 0U; s_rd_ofs = 0U; }
