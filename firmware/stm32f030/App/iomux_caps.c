#include "iomux_caps.h"
#include "iomux_board.h"
#include "tnb_protocol.h"

#include <string.h>

typedef struct {
  tnb_cap_desc_t desc;
  const char    *name;
} iomux_cap_entry_t;

/* 能力表：master 读一次即可建立设备模型（随 IOMUX_HW_V01A 切换 mux 规格） */
#if defined(IOMUX_HW_V01A)
#define IOMUX_MUX_CAP_MAX   7U
#define IOMUX_MUX_CAP_NAME  "mux8_hv"
#define IOMUX_MUX_CAP_NLEN  7U
#else
#define IOMUX_MUX_CAP_MAX   15U
#define IOMUX_MUX_CAP_NAME  "mux16"
#define IOMUX_MUX_CAP_NLEN  5U
#endif

static const iomux_cap_entry_t s_caps[] = {
  { { TNB_CAP_MUX,   0U, TNB_ACC_RW, IOMUX_MUX_CH_MAX,
      TNB_REG_MUX_CH, 0U, IOMUX_MUX_CAP_MAX, TNB_UNIT_CHANNEL, IOMUX_MUX_CAP_NLEN }, IOMUX_MUX_CAP_NAME },
  { { TNB_CAP_ADC,   0U, TNB_ACC_R,  IOMUX_ADC_CH_MAX,
      TNB_REG_ADC_ALL, 0U, 4095U, TNB_UNIT_RAW,     3U }, "adc" },
  { { TNB_CAP_PWM,   0U, TNB_ACC_RW, IOMUX_PWM_CH_MAX,
      TNB_REG_PWM_CH, 0U, 10000U,  TNB_UNIT_PCT100,  3U }, "pwm" },
  { { TNB_CAP_ALERT, 0U, TNB_ACC_R,  1U,
      TNB_REG_ALERT_CTRL, 0U, 1U,  TNB_UNIT_NONE,    5U }, "alert" },
};

#define IOMUX_CAP_COUNT ((uint8_t)(sizeof(s_caps) / sizeof(s_caps[0])))

uint8_t IomuxCaps_Count(void)
{
  return IOMUX_CAP_COUNT;
}

uint8_t IomuxCaps_GetDesc(uint8_t index, uint8_t *buf, uint8_t buf_size)
{
  const iomux_cap_entry_t *e;
  uint8_t hdr = (uint8_t)sizeof(tnb_cap_desc_t);
  uint8_t total;

  if ((index >= IOMUX_CAP_COUNT) || (buf == 0))
  {
    return 0U;
  }
  e = &s_caps[index];
  total = (uint8_t)(hdr + e->desc.name_len);
  if (buf_size < total)
  {
    return 0U;
  }

  memcpy(buf, &e->desc, hdr);
  memcpy(&buf[hdr], e->name, e->desc.name_len);
  return total;
}

static void put_be16(uint8_t *p, uint16_t v)
{
  p[0] = (uint8_t)(v >> 8);
  p[1] = (uint8_t)(v & 0xFFU);
}

void IomuxCaps_BuildUdid(uint8_t udid[16])
{
  uint8_t uid[12];

  IomuxBoard_ReadUid(uid);

  udid[0] = TNB_PROTO_VER;
  udid[1] = (uint8_t)(TNB_DEVCAP_PEC | TNB_DEVCAP_ALERT | TNB_DEVCAP_ARP);
  put_be16(&udid[2], TNB_VENDOR_TARS);
  put_be16(&udid[4], IOMUX_PRODUCT_ID);
  put_be16(&udid[6], IOMUX_FW_VER);
  udid[8] = IomuxBoard_BoardId();
  udid[9] = 0U;
  /* 末 6 字节：MCU UID 低 48 位（大端，作唯一仲裁尾） */
  udid[10] = uid[5];
  udid[11] = uid[4];
  udid[12] = uid[3];
  udid[13] = uid[2];
  udid[14] = uid[1];
  udid[15] = uid[0];
}
