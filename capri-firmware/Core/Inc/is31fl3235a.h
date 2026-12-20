// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef __IS31FL3235A_H
#define __IS31FL3235A_H

#include "stm32g0xx_hal.h"
#include "main.h"
#include <stdint.h>

#define IS31_I2C_ADDRESS        0x78    // 8-bit write address
#define IS31_NUM_CHANNELS       28

// Registers
#define IS31_REG_SHUTDOWN       0x00
#define IS31_REG_PWM_BASE       0x05
#define IS31_REG_UPDATE         0x25    // latches the PWM registers
#define IS31_REG_FREQ_CONTROL   0x4B

#define IS31_PWM_FREQ_3K3   0x00
#define IS31_PWM_FREQ_22K   0x01

#define IS31_EN_PORT            SD_LED_GPIO_Port
#define IS31_EN_PIN             SD_LED_Pin


typedef struct
{
    I2C_HandleTypeDef *hi2c;
    uint8_t pwm_buffer[IS31_NUM_CHANNELS];  // staged by IS31_SetPWM, sent by IS31_Update

    uint8_t tx_buffer[IS31_NUM_CHANNELS + 1];

    volatile uint8_t i2c_busy;
    volatile uint8_t pending_latch;         // write IS31_REG_UPDATE once the PWM transfer is done

} IS31_Handle_t;

HAL_StatusTypeDef IS31_Init(IS31_Handle_t *dev, I2C_HandleTypeDef *hi2c);
HAL_StatusTypeDef IS31_SetPWM(IS31_Handle_t *dev, uint8_t channel, uint8_t value);
HAL_StatusTypeDef IS31_Update(IS31_Handle_t *dev);
HAL_StatusTypeDef IS31_Clear(IS31_Handle_t *dev);

// Interrupt-driven writes, HAL_BUSY while a transfer is in progress
HAL_StatusTypeDef IS31_WriteReg_IT(IS31_Handle_t *dev, uint8_t reg, uint8_t data);
HAL_StatusTypeDef IS31_WriteBuffer_IT(IS31_Handle_t *dev,
                                             uint8_t start_reg,
                                             uint8_t *data,
                                             uint8_t length);

HAL_StatusTypeDef IS31_SetPWMFrequency(IS31_Handle_t *dev, uint8_t freq);

void IS31_Enable(void);
void IS31_Disable(void);

#endif /* __IS31FL3235A_H */
