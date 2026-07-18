#include "main.h"
#include "tnb_protocol.h"

extern I2C_HandleTypeDef hi2c1;

/*
 * I2C1 从机初始化。地址在 IomuxNode_ApplyI2cAddress() 中按板载 ID/枚举结果
 * 重新配置，这里给出默认 100kHz 时序（Timing 值针对 48MHz I2CCLK）。
 */
void MX_I2C1_Init(void)
{
  hi2c1.Instance = I2C1;
  hi2c1.Init.Timing = 0x10805E89U; /* 48MHz → 100kHz 标准模式（CubeMX 生成值，可按实测调整） */
  hi2c1.Init.OwnAddress1 = (uint32_t)(TNB_ADDR_RUNTIME_BASE << 1);
  hi2c1.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  hi2c1.Init.DualAddressMode = I2C_DUALADDRESS_ENABLE;
  hi2c1.Init.OwnAddress2 = (uint32_t)(TNB_ADDR_ARP << 1);
  hi2c1.Init.OwnAddress2Masks = I2C_OA2_NOMASK;
  hi2c1.Init.GeneralCallMode = I2C_GENERALCALL_ENABLE;
  hi2c1.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
  if (HAL_I2C_Init(&hi2c1) != HAL_OK)
  {
    Error_Handler();
  }
}
