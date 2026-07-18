#ifndef IOMUX_BOARD_H
#define IOMUX_BOARD_H

#include <stdint.h>
#include "tnb_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * tars-io-mux 板级抽象（STM32F030K6）。
 *
 * 硬件变体（编译期二选一）：
 *   默认 / IOMUX_HW_V01   — PCB v0_1，CD74HC4067，16 通道，EN 低有效
 *   -DIOMUX_HW_V01A       — PCB v0_1a，ADG1408，8 通道，EN 高有效，±Vs
 *
 * 公共引脚：
 *   MUX A0/A1/A2(/A3) : PB4, PB3, PA5(, PA4)
 *   MUX EN            : PB5
 *   ADC               : PA0..PA3
 *   PWM (TIM1)        : CH1=PA8 .. CH4=PA11
 *   ALERT             : PA15（EVENTOUT 网络，开漏低有效）
 *   I2C1              : PB6=SCL, PB7=SDA
 */

#if defined(IOMUX_HW_V01A)
#define IOMUX_MUX_CH_MAX     8U
#define IOMUX_PRODUCT_ID     TNB_PRODUCT_IO_MUX_HV
#define IOMUX_MUX_EN_ACTIVE_HIGH 1
#else
#define IOMUX_MUX_CH_MAX     16U
#define IOMUX_PRODUCT_ID     TNB_PRODUCT_IO_MUX
#define IOMUX_MUX_EN_ACTIVE_HIGH 0
#endif

#define IOMUX_ADC_CH_MAX     4U
#define IOMUX_PWM_CH_MAX     4U

/* 板载 ID：默认由编译期宏定义（烧录/焊接确定）。可被 board.c 中的弱实现覆盖。 */
#ifndef IOMUX_BOARD_ID
#define IOMUX_BOARD_ID       0U
#endif

#define IOMUX_FW_VER_MAJOR   1U
#if defined(IOMUX_HW_V01A)
#define IOMUX_FW_VER_MINOR   1U
#else
#define IOMUX_FW_VER_MINOR   0U
#endif
#define IOMUX_FW_VER         ((uint16_t)((IOMUX_FW_VER_MAJOR << 8) | IOMUX_FW_VER_MINOR))

void     IomuxBoard_Init(void);

/* 板载 ID（默认取 IOMUX_BOARD_ID 宏；可用弱函数改为读跳线/option byte） */
uint8_t  IomuxBoard_BoardId(void);

/* MCU 96 位 UID，写入 out[12] */
void     IomuxBoard_ReadUid(uint8_t out[12]);

/* MUX：选通道 0..CH_MAX-1；使能语义见 IOMUX_MUX_EN_ACTIVE_HIGH。返回 TNB_OK/TNB_ERR_* */
uint8_t  IomuxBoard_MuxSelect(uint8_t channel);
void     IomuxBoard_MuxEnable(uint8_t enable);
uint8_t  IomuxBoard_MuxChannel(void);
uint8_t  IomuxBoard_MuxEnabled(void);

/* ADC：读单通道原始码（12-bit）；ch 0..3 */
uint16_t IomuxBoard_AdcRead(uint8_t ch);
void     IomuxBoard_AdcReadAll(uint16_t out[IOMUX_ADC_CH_MAX]);

/* 芯片健康：内部温度(0.1C) 与 VDDA(mV)，基于 VREFINT/温度传感器校准 */
int16_t  IomuxBoard_TempC10(void);
uint16_t IomuxBoard_VddaMv(void);

/* PWM：配置某通道（ch 0..3）频率/占空比(0..10000)，并使能/禁用 */
uint8_t  IomuxBoard_PwmConfig(uint8_t ch, uint8_t enable, uint32_t freq_hz, uint16_t duty_pct100);

/* ALERT 线（PA15 开漏低有效）：assert=1 拉低，assert=0 释放 */
void     IomuxBoard_AlertAssert(uint8_t assert);

#ifdef __cplusplus
}
#endif

#endif /* IOMUX_BOARD_H */
