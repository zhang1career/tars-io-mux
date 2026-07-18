#include "iomux_board.h"
#include "tnb_protocol.h"
#include "main.h"

/* Core 层（CubeMX 生成）提供的外设句柄 */
extern ADC_HandleTypeDef  hadc;
extern TIM_HandleTypeDef  htim1;

/* MUX 控制引脚 */
#define MUX_S0_PORT   GPIOB
#define MUX_S0_PIN    GPIO_PIN_4
#define MUX_S1_PORT   GPIOB
#define MUX_S1_PIN    GPIO_PIN_3
#define MUX_S2_PORT   GPIOA
#define MUX_S2_PIN    GPIO_PIN_5
#define MUX_S3_PORT   GPIOA
#define MUX_S3_PIN    GPIO_PIN_4
#define MUX_EN_PORT   GPIOB
#define MUX_EN_PIN    GPIO_PIN_5   /* v0_1: ~E 低有效；v0_1a: EN 高有效 */

/* ALERT（PA15，原理图 EVENTOUT），开漏低有效 */
#define ALERT_PORT    GPIOA
#define ALERT_PIN     GPIO_PIN_15

/* F0 出厂校准值地址 */
#define VREFINT_CAL_ADDR   ((uint16_t *)0x1FFFF7BAU) /* @3.3V,30C */
#define TS_CAL1_ADDR       ((uint16_t *)0x1FFFF7B8U) /* 30C */
#define TS_CAL2_ADDR       ((uint16_t *)0x1FFFF7C2U) /* 110C */
#define VREFINT_CAL_VREF   3300U

/* ADC 逻辑通道 0..3 → 物理通道；4=TEMP,5=VREFINT（内部） */
static const uint32_t s_adc_chan[IOMUX_ADC_CH_MAX] = {
  ADC_CHANNEL_0, ADC_CHANNEL_1, ADC_CHANNEL_2, ADC_CHANNEL_3
};

static uint8_t s_mux_ch;
static uint8_t s_mux_en;

static void mux_write_gpio(void)
{
  HAL_GPIO_WritePin(MUX_S0_PORT, MUX_S0_PIN, (s_mux_ch & 0x01U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
  HAL_GPIO_WritePin(MUX_S1_PORT, MUX_S1_PIN, (s_mux_ch & 0x02U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
  HAL_GPIO_WritePin(MUX_S2_PORT, MUX_S2_PIN, (s_mux_ch & 0x04U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
#if IOMUX_MUX_CH_MAX > 8U
  HAL_GPIO_WritePin(MUX_S3_PORT, MUX_S3_PIN, (s_mux_ch & 0x08U) ? GPIO_PIN_SET : GPIO_PIN_RESET);
#else
  /* v0_1a ADG1408: only A0..A2; keep PA4 low */
  HAL_GPIO_WritePin(MUX_S3_PORT, MUX_S3_PIN, GPIO_PIN_RESET);
#endif
#if IOMUX_MUX_EN_ACTIVE_HIGH
  /* ADG1408: EN high = enabled */
  HAL_GPIO_WritePin(MUX_EN_PORT, MUX_EN_PIN, s_mux_en ? GPIO_PIN_SET : GPIO_PIN_RESET);
#else
  /* CD74HC4067: ~E low = enabled */
  HAL_GPIO_WritePin(MUX_EN_PORT, MUX_EN_PIN, s_mux_en ? GPIO_PIN_RESET : GPIO_PIN_SET);
#endif
}

void IomuxBoard_Init(void)
{
  GPIO_InitTypeDef gpio = {0};

  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  /* MUX 选择/使能引脚：推挽输出 */
  gpio.Mode = GPIO_MODE_OUTPUT_PP;
  gpio.Pull = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_FREQ_LOW;

  gpio.Pin = MUX_S0_PIN; HAL_GPIO_Init(MUX_S0_PORT, &gpio);
  gpio.Pin = MUX_S1_PIN; HAL_GPIO_Init(MUX_S1_PORT, &gpio);
  gpio.Pin = MUX_S2_PIN; HAL_GPIO_Init(MUX_S2_PORT, &gpio);
  gpio.Pin = MUX_S3_PIN; HAL_GPIO_Init(MUX_S3_PORT, &gpio);
  gpio.Pin = MUX_EN_PIN; HAL_GPIO_Init(MUX_EN_PORT, &gpio);

  /* ALERT：开漏，默认释放（高，靠 master 端上拉） */
  gpio.Mode = GPIO_MODE_OUTPUT_OD;
  gpio.Pull = GPIO_NOPULL;
  gpio.Pin = ALERT_PIN;
  HAL_GPIO_Init(ALERT_PORT, &gpio);
  HAL_GPIO_WritePin(ALERT_PORT, ALERT_PIN, GPIO_PIN_SET);

  s_mux_ch = 0U;
  s_mux_en = 0U;
  mux_write_gpio();
}

uint8_t __attribute__((weak)) IomuxBoard_BoardId(void)
{
  return (uint8_t)IOMUX_BOARD_ID;
}

void IomuxBoard_ReadUid(uint8_t out[12])
{
  const uint8_t *uid = (const uint8_t *)UID_BASE; /* 0x1FFFF7AC on F0 */
  uint8_t i;

  for (i = 0U; i < 12U; i++)
  {
    out[i] = uid[i];
  }
}

uint8_t IomuxBoard_MuxSelect(uint8_t channel)
{
  if (channel >= IOMUX_MUX_CH_MAX)
  {
    return TNB_ERR_PARAM;
  }
  s_mux_ch = channel;
  mux_write_gpio();
  return TNB_OK;
}

void IomuxBoard_MuxEnable(uint8_t enable)
{
  s_mux_en = (enable != 0U) ? 1U : 0U;
  mux_write_gpio();
}

uint8_t IomuxBoard_MuxChannel(void)  { return s_mux_ch; }
uint8_t IomuxBoard_MuxEnabled(void)  { return s_mux_en; }

static uint16_t adc_read_channel(uint32_t channel)
{
  ADC_ChannelConfTypeDef cfg = {0};
  uint16_t value = 0U;

  cfg.Channel = channel;
  cfg.Rank = ADC_RANK_CHANNEL_NUMBER;
  cfg.SamplingTime = ADC_SAMPLETIME_239CYCLES_5;
  if (HAL_ADC_ConfigChannel(&hadc, &cfg) != HAL_OK)
  {
    return 0U;
  }

  if (HAL_ADC_Start(&hadc) == HAL_OK)
  {
    if (HAL_ADC_PollForConversion(&hadc, 5U) == HAL_OK)
    {
      value = (uint16_t)HAL_ADC_GetValue(&hadc);
    }
  }
  HAL_ADC_Stop(&hadc);
  return value;
}

uint16_t IomuxBoard_AdcRead(uint8_t ch)
{
  if (ch >= IOMUX_ADC_CH_MAX)
  {
    return 0U;
  }
  return adc_read_channel(s_adc_chan[ch]);
}

void IomuxBoard_AdcReadAll(uint16_t out[IOMUX_ADC_CH_MAX])
{
  uint8_t i;
  for (i = 0U; i < IOMUX_ADC_CH_MAX; i++)
  {
    out[i] = adc_read_channel(s_adc_chan[i]);
  }
}

uint16_t IomuxBoard_VddaMv(void)
{
  uint16_t vref_cal = *VREFINT_CAL_ADDR;
  uint16_t vref_now = adc_read_channel(ADC_CHANNEL_VREFINT);

  if (vref_now == 0U)
  {
    return 0U;
  }
  /* VDDA = 3.3V * VREFINT_CAL / VREFINT_now */
  return (uint16_t)(((uint32_t)VREFINT_CAL_VREF * vref_cal) / vref_now);
}

int16_t IomuxBoard_TempC10(void)
{
  int32_t ts_cal1 = (int32_t)(*TS_CAL1_ADDR);
  int32_t ts_cal2 = (int32_t)(*TS_CAL2_ADDR);
  int32_t raw = (int32_t)adc_read_channel(ADC_CHANNEL_TEMPSENSOR);
  int32_t vdda = (int32_t)IomuxBoard_VddaMv();
  int32_t t_c10;

  /* 将采样归一化到校准时的 3.3V 参考 */
  if (vdda > 0)
  {
    raw = (raw * vdda) / VREFINT_CAL_VREF;
  }
  if (ts_cal2 == ts_cal1)
  {
    return 0;
  }
  /* T(0.1C) = (110-30)*10 * (raw - cal1)/(cal2 - cal1) + 30*10 */
  t_c10 = ((int32_t)800 * (raw - ts_cal1)) / (ts_cal2 - ts_cal1) + 300;
  return (int16_t)t_c10;
}

uint8_t IomuxBoard_PwmConfig(uint8_t ch, uint8_t enable, uint32_t freq_hz, uint16_t duty_pct100)
{
  uint32_t tim_clk = 48000000UL; /* TIM1 时钟（默认 48MHz） */
  uint32_t period;
  uint32_t psc = 0U;
  uint32_t arr;
  uint32_t ccr;
  uint32_t hal_ch;

  if ((ch >= IOMUX_PWM_CH_MAX) || (duty_pct100 > 10000U))
  {
    return TNB_ERR_PARAM;
  }
  if (freq_hz == 0U)
  {
    freq_hz = 1000U;
  }

  /* 选 psc 使 ARR 落在 16 位范围 */
  period = tim_clk / freq_hz;
  while (period > 0x10000UL)
  {
    psc++;
    period = tim_clk / ((psc + 1U) * freq_hz);
  }
  arr = (period > 0U) ? (period - 1U) : 0U;
  ccr = (arr + 1U) * duty_pct100 / 10000U;

  __HAL_TIM_SET_PRESCALER(&htim1, psc);
  __HAL_TIM_SET_AUTORELOAD(&htim1, arr);

  switch (ch)
  {
    case 0U: hal_ch = TIM_CHANNEL_1; break;
    case 1U: hal_ch = TIM_CHANNEL_2; break;
    case 2U: hal_ch = TIM_CHANNEL_3; break;
    default: hal_ch = TIM_CHANNEL_4; break;
  }

  __HAL_TIM_SET_COMPARE(&htim1, hal_ch, ccr);

  if (enable != 0U)
  {
    HAL_TIM_PWM_Start(&htim1, hal_ch);
    __HAL_TIM_MOE_ENABLE(&htim1); /* 高级定时器需要主输出使能 */
  }
  else
  {
    HAL_TIM_PWM_Stop(&htim1, hal_ch);
  }
  return TNB_OK;
}

void IomuxBoard_AlertAssert(uint8_t assert)
{
  /* 开漏低有效：assert → 拉低；release → 释放（高） */
  HAL_GPIO_WritePin(ALERT_PORT, ALERT_PIN, (assert != 0U) ? GPIO_PIN_RESET : GPIO_PIN_SET);
}
