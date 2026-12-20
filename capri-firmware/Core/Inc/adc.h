// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef __ADC_H
#define __ADC_H

#include "stm32g0xx_hal.h"


extern ADC_HandleTypeDef hadc1;

// Blocking single conversion, 0 on error
uint16_t Adc_ReadChannel(ADC_HandleTypeDef *hadc, uint32_t channel);


#endif /* __ADC_H */