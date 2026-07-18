#include "main.h"

extern I2C_HandleTypeDef hi2c1;

void NMI_Handler(void)          { }
void HardFault_Handler(void)    { for (;;) { } }
void SVC_Handler(void)          { }
void PendSV_Handler(void)       { }

void SysTick_Handler(void)
{
  HAL_IncTick();
}

/* STM32F0 的 I2C1 事件/错误共用同一中断向量 */
void I2C1_IRQHandler(void)
{
  if (hi2c1.Instance->ISR & (I2C_ISR_BERR | I2C_ISR_ARLO | I2C_ISR_OVR))
  {
    HAL_I2C_ER_IRQHandler(&hi2c1);
  }
  else
  {
    HAL_I2C_EV_IRQHandler(&hi2c1);
  }
}
