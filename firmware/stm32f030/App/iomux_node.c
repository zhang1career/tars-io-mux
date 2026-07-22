#include "iomux_node.h"
#include "iomux_board.h"
#include "iomux_caps.h"
#include "tnb_protocol.h"
#include "tnb_crc.h"

#include <string.h>

/* ---- 引擎状态 ---- */
typedef struct {
  I2C_HandleTypeDef *hi2c;
  uint8_t  addr;        /* 当前主地址（7-bit） */
  uint8_t  resolved;    /* AR：是否已被 master 解析 */
  uint8_t  reg_ptr;     /* 当前寄存器指针 */
  uint8_t  cap_index;   /* CAP_DESC 读取索引 */

  /* 控制影子 */
  uint8_t  adc_sel;
  uint8_t  pwm_ch;
  uint8_t  pwm_en;
  uint32_t pwm_freq_hz;
  uint16_t pwm_duty;
  uint8_t  alert_ctrl;

  /* 健康 */
  uint8_t  status;
  uint16_t fault_flags;
  uint32_t uptime_s;
  int16_t  temp_c10;
  uint16_t vdda_mv;
  uint8_t  heartbeat;
  uint8_t  last_err;

  uint8_t  udid[TNB_UDID_LEN];
  uint32_t tick_ms;
} iomux_node_t;

static iomux_node_t s_node;

/* 读事务开始时刷新的寄存器视图快照（小端） */
static uint8_t s_view[TNB_REG_SPACE_SIZE];

static void put16(uint8_t *p, uint16_t v)
{
  p[0] = (uint8_t)(v & 0xFFU);
  p[1] = (uint8_t)(v >> 8);
}

static void put32(uint8_t *p, uint32_t v)
{
  p[0] = (uint8_t)(v & 0xFFU);
  p[1] = (uint8_t)((v >> 8) & 0xFFU);
  p[2] = (uint8_t)((v >> 16) & 0xFFU);
  p[3] = (uint8_t)((v >> 24) & 0xFFU);
}

static uint16_t get16(const uint8_t *p)
{
  return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t get32(const uint8_t *p)
{
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
         ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

void IomuxNode_Init(I2C_HandleTypeDef *hi2c)
{
  uint8_t uid[12];

  memset(&s_node, 0, sizeof(s_node));
  s_node.hi2c = hi2c;
  s_node.addr = TNB_ADDR_FROM_BOARD_ID(IomuxBoard_BoardId());
  s_node.resolved = 0U;
  s_node.pwm_freq_hz = 1000U;
  s_node.alert_ctrl = 1U;
  s_node.status = TNB_ST_READY;

  IomuxCaps_BuildUdid(s_node.udid);
  IomuxBoard_ReadUid(uid);

  IomuxNode_ApplyI2cAddress();
}

uint8_t IomuxNode_PrimaryAddr(void)  { return s_node.addr; }
uint8_t IomuxNode_IsResolved(void)   { return s_node.resolved; }

/* ---- 健康采样 + 告警评估 ---- */
void IomuxNode_Task(void)
{
  s_node.tick_ms += 100U;
  if (s_node.tick_ms >= 1000U)
  {
    s_node.tick_ms = 0U;
    s_node.uptime_s++;
  }
  s_node.heartbeat++;

  s_node.temp_c10 = IomuxBoard_TempC10();
  s_node.vdda_mv = IomuxBoard_VddaMv();

  /* 过温判定示例阈值 85.0C */
  if (s_node.temp_c10 > 850)
  {
    s_node.fault_flags |= TNB_FLT_OVERTEMP;
    s_node.status |= (TNB_ST_OVERTEMP | TNB_ST_FAULT);
  }

  /* 告警线：有锁存故障且允许时拉低 */
  if ((s_node.alert_ctrl & 0x01U) && (s_node.fault_flags != 0U))
  {
    IomuxBoard_AlertAssert(1U);
    s_node.status |= TNB_ST_ALERT;
  }
  else
  {
    IomuxBoard_AlertAssert(0U);
    s_node.status &= (uint8_t)~TNB_ST_ALERT;
  }
}

/* ---- 读：刷新寄存器视图 ---- */
static void refresh_view(void)
{
  uint16_t adc[IOMUX_ADC_CH_MAX];
  uint16_t sel_val;
  uint8_t i;

  memset(s_view, 0, sizeof(s_view));

  s_view[TNB_REG_PROTO_VER] = TNB_PROTO_VER;
  s_view[TNB_REG_STATUS]    = s_node.status;
  put16(&s_view[TNB_REG_VENDOR_ID],  (uint16_t)TNB_VENDOR_TARS);
  put16(&s_view[TNB_REG_PRODUCT_ID], (uint16_t)IOMUX_PRODUCT_ID);
  put16(&s_view[TNB_REG_FW_VER],     IOMUX_FW_VER);
  s_view[TNB_REG_BOARD_ID]  = IomuxBoard_BoardId();
  s_view[TNB_REG_ADDR]      = s_node.addr;
  s_view[TNB_REG_CAP_COUNT] = IomuxCaps_Count();
  s_view[TNB_REG_PROFILE]   = TNB_PROFILE_FULL;
  IomuxBoard_ReadUid(&s_view[TNB_REG_UID]);

  put16(&s_view[TNB_REG_FAULT_FLAGS], s_node.fault_flags);
  put32(&s_view[TNB_REG_UPTIME_S],    s_node.uptime_s);
  put16(&s_view[TNB_REG_TEMP_C10],    (uint16_t)s_node.temp_c10);
  put16(&s_view[TNB_REG_VDDA_MV],     s_node.vdda_mv);
  s_view[TNB_REG_HEARTBEAT] = s_node.heartbeat;
  s_view[TNB_REG_LAST_ERR]  = s_node.last_err;
  /* FULL mirror of PROFILE transport constants (introspection only). */
  s_view[TNB_REG_MAX_WRITE_PAYLOAD] = TNB_MAX_WRITE_PAYLOAD_FULL;
  s_view[TNB_REG_MAX_READ_BURST]    = TNB_MAX_READ_BURST_FULL;
  s_view[TNB_REG_XFER_FLAGS]        = TNB_XFER_FLAGS_FULL;

  s_view[TNB_REG_MUX_CH] = IomuxBoard_MuxChannel();
  s_view[TNB_REG_MUX_EN] = IomuxBoard_MuxEnabled();
  s_view[TNB_REG_ADC_SEL] = s_node.adc_sel;

  IomuxBoard_AdcReadAll(adc);
  sel_val = adc[s_node.adc_sel & 0x03U];
  put16(&s_view[TNB_REG_ADC_VAL], sel_val);
  for (i = 0U; i < IOMUX_ADC_CH_MAX; i++)
  {
    put16(&s_view[TNB_REG_ADC_ALL + (uint16_t)(i * 2U)], adc[i]);
  }

  s_view[TNB_REG_PWM_CH] = s_node.pwm_ch;
  s_view[TNB_REG_PWM_EN] = s_node.pwm_en;
  put32(&s_view[TNB_REG_PWM_FREQ_HZ], s_node.pwm_freq_hz);
  put16(&s_view[TNB_REG_PWM_DUTY],    s_node.pwm_duty);
  s_view[TNB_REG_ALERT_CTRL] = s_node.alert_ctrl;
}

/* ---- 写：单寄存器分发 ---- */
static void write_reg(uint8_t reg, uint8_t val)
{
  switch (reg)
  {
    case TNB_REG_MUX_CH:
      if (IomuxBoard_MuxSelect(val) != TNB_OK)
      {
        s_node.last_err = TNB_ERR_PARAM;
        s_node.fault_flags |= TNB_FLT_MUX;
      }
      break;
    case TNB_REG_MUX_EN:
      IomuxBoard_MuxEnable(val);
      break;
    case TNB_REG_ADC_SEL:
      if (val < IOMUX_ADC_CH_MAX) { s_node.adc_sel = val; }
      else { s_node.last_err = TNB_ERR_PARAM; }
      break;
    case TNB_REG_PWM_CH:
      if (val < IOMUX_PWM_CH_MAX) { s_node.pwm_ch = val; }
      else { s_node.last_err = TNB_ERR_PARAM; }
      break;
    case TNB_REG_PWM_EN:
      s_node.pwm_en = (val != 0U) ? 1U : 0U;
      IomuxBoard_PwmConfig(s_node.pwm_ch, s_node.pwm_en, s_node.pwm_freq_hz, s_node.pwm_duty);
      break;
    case TNB_REG_ALERT_CTRL:
      s_node.alert_ctrl = val;
      break;
    case TNB_REG_ALERT_CLEAR:
      if (val != 0U)
      {
        s_node.fault_flags = 0U;
        s_node.status &= (uint8_t)~(TNB_ST_FAULT | TNB_ST_OVERTEMP | TNB_ST_MUX_FAULT | TNB_ST_ALERT);
        IomuxBoard_AlertAssert(0U);
      }
      break;
    case TNB_REG_CAP_INDEX:
      s_node.cap_index = val;
      break;
    default:
      s_node.last_err = TNB_ERR_UNSUPPORTED;
      break;
  }
}

/* 多字节控制寄存器（freq/duty）需要整体写入，单独处理 */
static void write_payload(uint8_t reg, const uint8_t *data, uint16_t len)
{
  uint16_t i = 0U;

  while (i < len)
  {
    uint8_t r = (uint8_t)(reg + i);

    if (r == TNB_REG_PWM_FREQ_HZ && (len - i) >= 4U)
    {
      s_node.pwm_freq_hz = get32(&data[i]);
      IomuxBoard_PwmConfig(s_node.pwm_ch, s_node.pwm_en, s_node.pwm_freq_hz, s_node.pwm_duty);
      i += 4U;
      continue;
    }
    if (r == TNB_REG_PWM_DUTY && (len - i) >= 2U)
    {
      s_node.pwm_duty = get16(&data[i]);
      IomuxBoard_PwmConfig(s_node.pwm_ch, s_node.pwm_en, s_node.pwm_freq_hz, s_node.pwm_duty);
      i += 2U;
      continue;
    }
    write_reg(r, data[i]);
    i++;
  }
}

/* ---- ARP：GET_UDID 应答 ---- */
static uint16_t arp_get_udid(uint8_t *buf, uint16_t cap)
{
  uint8_t pref = TNB_ADDR_FROM_BOARD_ID(IomuxBoard_BoardId());
  uint8_t crc = 0U;

  if (cap < (TNB_UDID_LEN + 2U))
  {
    return 0U;
  }
  memcpy(buf, s_node.udid, TNB_UDID_LEN);
  buf[TNB_UDID_LEN] = pref;
  crc = TnbCrc_Buf(0U, buf, TNB_UDID_LEN + 1U);
  buf[TNB_UDID_LEN + 1U] = crc;
  return TNB_UDID_LEN + 2U;
}

/* ---- ARP：ASSIGN 处理 ---- */
static void arp_assign(const uint8_t *data, uint16_t len)
{
  uint8_t assigned;

  if (len < (TNB_UDID_LEN + 1U))
  {
    return;
  }
  if (memcmp(data, s_node.udid, TNB_UDID_LEN) != 0)
  {
    return; /* 非本节点 */
  }
  assigned = data[TNB_UDID_LEN];
  if ((assigned < TNB_ADDR_RUNTIME_BASE) || (assigned > TNB_ADDR_RUNTIME_MAX))
  {
    return;
  }
  s_node.addr = assigned;
  s_node.resolved = 1U;
  IomuxNode_ApplyI2cAddress();
}

/* ---- 传输回调 ---- */
void IomuxNode_OnWrite(iomux_match_t kind, const uint8_t *data, uint16_t len)
{
  if ((data == 0) || (len == 0U))
  {
    return;
  }

  if (kind == IOMUX_MATCH_GENERAL)
  {
    if (data[0] == TNB_GC_ARP_PREPARE)
    {
      s_node.resolved = 0U;      /* 重回未解析，重新参与枚举 */
      IomuxNode_ApplyI2cAddress();
    }
    else if (data[0] == TNB_GC_RESET)
    {
      NVIC_SystemReset();
    }
    return;
  }

  if (kind == IOMUX_MATCH_ARP)
  {
    arp_assign(data, len); /* ARP 写 = ASSIGN */
    return;
  }

  /* 主地址写：首字节为寄存器指针 */
  s_node.reg_ptr = data[0];
  if (len > 1U)
  {
    write_payload(data[0], &data[1], (uint16_t)(len - 1U));
  }
}

uint16_t IomuxNode_OnRead(iomux_match_t kind, uint8_t *buf, uint16_t cap)
{
  if ((buf == 0) || (cap == 0U))
  {
    return 0U;
  }

  if (kind == IOMUX_MATCH_ARP)
  {
    if (s_node.resolved)
    {
      return 0U; /* 已解析：NACK，不参与本轮仲裁 */
    }
    return arp_get_udid(buf, cap);
  }

  /* CAP_DESC 块读 */
  if (s_node.reg_ptr == TNB_REG_CAP_DESC)
  {
    return IomuxCaps_GetDesc(s_node.cap_index, buf, (uint8_t)((cap > 255U) ? 255U : cap));
  }

  /* 普通寄存器读：从视图快照返回，自增 */
  refresh_view();
  {
    uint16_t start = s_node.reg_ptr;
    uint16_t n = 0U;
    while ((n < cap) && ((start + n) < TNB_REG_SPACE_SIZE))
    {
      buf[n] = s_view[start + n];
      n++;
    }
    return n;
  }
}
