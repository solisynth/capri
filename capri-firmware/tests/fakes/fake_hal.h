// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

/* Test-side controls for the fake HAL */
#ifndef FAKE_HAL_H
#define FAKE_HAL_H

#include "stm32g0xx_hal.h"

#define FAKE_FLASH_SIZE 0x20000U    // whole 128 KB, indexed by address - FLASH_BASE

extern uint8_t  fake_flash[FAKE_FLASH_SIZE];
extern uint32_t fake_flash_erase_count;     // pages erased
extern uint32_t fake_flash_program_count;   // doublewords programmed
extern bool     fake_flash_fail;            // make erase/program fail

uint16_t Adc_ReadChannel(ADC_HandleTypeDef *hadc, uint32_t channel);

#endif /* FAKE_HAL_H */
