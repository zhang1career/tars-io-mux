#include "tnb_slave_lite.h"
#include "tnb_protocol.h"

#include <avr/pgmspace.h>

#ifndef BOARD_CAP_COUNT
#define BOARD_CAP_COUNT 1U
#endif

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
/* Identity 0x00..0x0B snapshot (status byte read live). */
static uint8_t  s_id[12];

static const uint8_t s_cap_blob[] PROGMEM = {
  TNB_CAP_MUX, 0U, TNB_ACC_RW, 8U,
  TNB_REG_MUX_CH, 0U,
  0U, 0U,
  7U, 0U,
  TNB_UNIT_CHANNEL,
  4U,
  'm','u','x','8'
};

static void rebuild_id(void)
{
  uint16_t pid = Board_ProductId();
  uint16_t fw = Board_FwVer();

  s_id[0] = TNB_PROTO_VER;
  s_id[1] = s_status;
  s_id[2] = (uint8_t)(TNB_VENDOR_TARS & 0xFFU);
  s_id[3] = (uint8_t)(TNB_VENDOR_TARS >> 8);
  s_id[4] = (uint8_t)(pid & 0xFFU);
  s_id[5] = (uint8_t)(pid >> 8);
  s_id[6] = (uint8_t)(fw & 0xFFU);
  s_id[7] = (uint8_t)(fw >> 8);
  s_id[8] = s_board_id;
  s_id[9] = s_addr;
  s_id[10] = BOARD_CAP_COUNT;
  s_id[11] = TNB_PROFILE_LITE;
}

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
  rebuild_id();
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
    {
      v = pgm_read_byte(&s_cap_blob[s_rd_ofs]);
    }
  }
  else if (a < 12U)
  {
    v = (a == TNB_REG_STATUS) ? s_status : s_id[a];
  }
  else if (a == TNB_REG_HEARTBEAT) { v = s_heartbeat; }
  else if (a == TNB_REG_LAST_ERR)  { v = s_last_err; }
  else if (a == TNB_REG_I2C_OK)    { v = s_i2c_ok; }
  else if (a == TNB_REG_MUX_CH)    { v = Board_MuxGet(); }
  else if (a == TNB_REG_MUX_EN)    { v = 1U; }

  s_rd_ofs++;
  return v;
}

void TnbLite_OnStop(void) { s_have_reg = 0U; s_rd_ofs = 0U; }
