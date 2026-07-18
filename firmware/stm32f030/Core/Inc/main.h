#ifndef MAIN_H
#define MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f0xx_hal.h"

void Error_Handler(void);

void MX_I2C1_Init(void);
void MX_ADC_Init(void);
void MX_TIM1_Init(void);

#ifdef __cplusplus
}
#endif

#endif /* MAIN_H */
