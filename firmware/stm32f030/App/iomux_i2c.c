#include "iomux_node.h"
#include "tnb_protocol.h"
#include "main.h"

/*
 * I2C 从机传输层 —— 绑定 STM32F0 (I2Cv2) HAL 中断回调到 TNB 协议引擎。
 *
 * 采用“监听 + 逐字节序列接收”模型，适配寄存器式从机的不定长事务：
 *   - 写事务：master 发地址(W) → 逐字节收入 s_rx；STOP 时在 ListenCplt 处理。
 *   - 读事务：master 发地址(R) → 先冲刷可能的寄存器指针写(重复起始)，再发送应答。
 *
 * 需在硬件上联调；I2C1 已由 Core/Src/i2c.c 的 MX_I2C1_Init() 初始化。
 */

extern I2C_HandleTypeDef hi2c1;

#define IOMUX_RX_MAX   64U
#define IOMUX_TX_MAX   64U

static uint8_t s_rx[IOMUX_RX_MAX];
static uint8_t s_tx[IOMUX_TX_MAX];
static volatile uint16_t s_rx_len;
static volatile uint8_t  s_receiving;
static iomux_match_t     s_write_kind;

static iomux_match_t match_kind(uint8_t addr_code)
{
  uint8_t a7 = (uint8_t)(addr_code >> 1);

  if (a7 == TNB_ADDR_GENERAL_CALL) { return IOMUX_MATCH_GENERAL; }
  if (a7 == TNB_ADDR_ARP)          { return IOMUX_MATCH_ARP; }
  return IOMUX_MATCH_PRIMARY;
}

/* 运行时（重）配置从地址：主地址 + 未解析时附带 ARP 地址 + General Call */
void IomuxNode_ApplyI2cAddress(void)
{
  HAL_I2C_DeInit(&hi2c1);

  hi2c1.Init.OwnAddress1 = (uint32_t)(IomuxNode_PrimaryAddr() << 1);
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;

  if (IomuxNode_IsResolved() == 0U)
  {
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_ENABLE;
    hi2c1.Init.OwnAddress2 = (uint32_t)(TNB_ADDR_ARP << 1);
    hi2c1.Init.OwnAddress2Masks = I2C_OA2_NOMASK;
  }
  else
  {
    hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_DISABLE;
    hi2c1.Init.OwnAddress2 = 0U;
  }
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_ENABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;

  (void)HAL_I2C_Init(&hi2c1);
  (void)HAL_I2C_EnableListen_IT(&hi2c1);
}

void HAL_I2C_AddrCallback(I2C_HandleTypeDef *hi2c, uint8_t TransferDirection, uint16_t AddrMatchCode)
{
  iomux_match_t kind = match_kind((uint8_t)AddrMatchCode);

  if (TransferDirection == I2C_DIRECTION_TRANSMIT)
  {
    /* master 写：逐字节接收 */
    s_write_kind = kind;
    s_rx_len = 0U;
    s_receiving = 1U;
    (void)HAL_I2C_Slave_Seq_Receive_IT(hi2c, &s_rx[0], 1U, I2C_FIRST_FRAME);
  }
  else
  {
    uint16_t n;

    /* 重复起始读之前若有寄存器指针写，先冲刷 */
    if ((s_receiving != 0U) && (s_rx_len > 0U))
    {
      IomuxNode_OnWrite(s_write_kind, s_rx, s_rx_len);
    }
    s_receiving = 0U;
    s_rx_len = 0U;

    n = IomuxNode_OnRead(kind, s_tx, IOMUX_TX_MAX);
    if (n == 0U)
    {
      /* 应 NACK（如已解析节点的 ARP 读）：发送单字节哨兵，master 侧据此判定无应答 */
      s_tx[0] = 0xFFU;
      n = 1U;
    }
    (void)HAL_I2C_Slave_Seq_Transmit_IT(hi2c, s_tx, n, I2C_FIRST_AND_LAST_FRAME);
  }
}

void HAL_I2C_SlaveRxCpltCallback(I2C_HandleTypeDef *hi2c)
{
  if (s_rx_len < (IOMUX_RX_MAX - 1U))
  {
    s_rx_len++;
    (void)HAL_I2C_Slave_Seq_Receive_IT(hi2c, &s_rx[s_rx_len], 1U, I2C_NEXT_FRAME);
  }
}

void HAL_I2C_SlaveTxCpltCallback(I2C_HandleTypeDef *hi2c)
{
  (void)hi2c;
}

void HAL_I2C_ListenCpltCallback(I2C_HandleTypeDef *hi2c)
{
  /* STOP：若处于接收态且有数据，则为纯写事务，处理之 */
  if ((s_receiving != 0U) && (s_rx_len > 0U))
  {
    IomuxNode_OnWrite(s_write_kind, s_rx, s_rx_len);
  }
  s_receiving = 0U;
  s_rx_len = 0U;
  (void)HAL_I2C_EnableListen_IT(hi2c);
}

void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *hi2c)
{
  /*
   * F0 HAL often signals master STOP during a slave Seq receive as AF/error
   * before (or instead of) ListenCplt. Commit any pending write first —
   * otherwise Mem_Write ACKs on the wire but never updates registers.
   */
  if ((s_receiving != 0U) && (s_rx_len > 0U))
  {
    IomuxNode_OnWrite(s_write_kind, s_rx, s_rx_len);
  }
  s_receiving = 0U;
  s_rx_len = 0U;
  (void)HAL_I2C_EnableListen_IT(hi2c);
}
