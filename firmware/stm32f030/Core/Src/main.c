#include "main.h"
#include "iomux_board.h"
#include "iomux_node.h"

I2C_HandleTypeDef hi2c1;
ADC_HandleTypeDef hadc;
TIM_HandleTypeDef htim1;

static void SystemClock_Config(void);

int main(void)
{
  HAL_Init();
  SystemClock_Config();

  MX_ADC_Init();
  MX_TIM1_Init();
  MX_I2C1_Init();

  IomuxBoard_Init();
  IomuxNode_Init(&hi2c1); /* 内部会配置从地址并启动监听 */

  for (;;)
  {
    IomuxNode_Task();
    HAL_Delay(100);
  }
}

/* HSE 8MHz → PLL ×6 = 48MHz SYSCLK */
static void SystemClock_Config(void)
{
  RCC_OscInitTypeDef osc = {0};
  RCC_ClkInitTypeDef clk = {0};
  RCC_PeriphCLKInitTypeDef periph = {0};

  osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  osc.HSEState = RCC_HSE_ON;
  osc.PLL.PLLState = RCC_PLL_ON;
  osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  osc.PLL.PLLMUL = RCC_PLL_MUL6;
  osc.PLL.PREDIV = RCC_PREDIV_DIV1;
  if (HAL_RCC_OscConfig(&osc) != HAL_OK)
  {
    Error_Handler();
  }

  clk.ClockType = RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_HCLK |
                  RCC_CLOCKTYPE_PCLK1;
  clk.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  clk.AHBCLKDivider = RCC_SYSCLK_DIV1;
  clk.APB1CLKDivider = RCC_HCLK_DIV1;
  if (HAL_RCC_ClockConfig(&clk, FLASH_LATENCY_1) != HAL_OK)
  {
    Error_Handler();
  }

  /* I2C1 时钟源取 SYSCLK，ADC 用异步时钟 */
  periph.PeriphClockSelection = RCC_PERIPHCLK_I2C1;
  periph.I2c1ClockSelection = RCC_I2C1CLKSOURCE_SYSCLK;
  (void)HAL_RCCEx_PeriphCLKConfig(&periph);
}

void Error_Handler(void)
{
  __disable_irq();
  for (;;)
  {
  }
}
