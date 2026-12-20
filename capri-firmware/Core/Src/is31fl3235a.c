// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#include "is31fl3235a.h"
#include "stm32g0xx_hal_i2c.h"


// Blocking writes, used during init
static HAL_StatusTypeDef IS31_WriteReg(IS31_Handle_t *dev, uint8_t reg, uint8_t data)
{
    uint8_t buffer[2];
    buffer[0] = reg;
    buffer[1] = data;

    return HAL_I2C_Master_Transmit(dev->hi2c,
                                   IS31_I2C_ADDRESS,
                                   buffer,
                                   2,
                                   HAL_MAX_DELAY);
}

HAL_StatusTypeDef IS31_WriteReg_IT(IS31_Handle_t *dev,
                                          uint8_t reg,
                                          uint8_t data)
{
    if(dev->i2c_busy)
        return HAL_BUSY;

    dev->tx_buffer[0] = reg;
    dev->tx_buffer[1] = data;

    dev->i2c_busy = 1;

    return HAL_I2C_Master_Transmit_IT(dev->hi2c,
                                      IS31_I2C_ADDRESS,
                                      dev->tx_buffer,
                                      2);
}

// Consecutive registers starting at start_reg
static HAL_StatusTypeDef IS31_WriteBuffer(IS31_Handle_t *dev,
                                          uint8_t start_reg,
                                          uint8_t *data,
                                          uint8_t length)
{
    uint8_t buffer[IS31_NUM_CHANNELS + 1];

    buffer[0] = start_reg;

    for(uint8_t i = 0; i < length; i++)
        buffer[i + 1] = data[i];

    return HAL_I2C_Master_Transmit(dev->hi2c,
                                   IS31_I2C_ADDRESS,
                                   buffer,
                                   length + 1, 
                                   HAL_MAX_DELAY);
}



HAL_StatusTypeDef IS31_WriteBuffer_IT(IS31_Handle_t *dev,
                                             uint8_t start_reg,
                                             uint8_t *data,
                                             uint8_t length)
{
    if(length > IS31_NUM_CHANNELS)
        return HAL_ERROR;

    if(dev->i2c_busy)
        return HAL_BUSY;

    dev->tx_buffer[0] = start_reg;

    for(uint8_t i = 0; i < length; i++)
        dev->tx_buffer[i + 1] = data[i];

    dev->i2c_busy = 1;

    return HAL_I2C_Master_Transmit_IT(dev->hi2c,
                                      IS31_I2C_ADDRESS,
                                      dev->tx_buffer,
                                      length + 1);
}


HAL_StatusTypeDef IS31_Init(IS31_Handle_t *dev, I2C_HandleTypeDef *hi2c)
{
    IS31_Enable();
    HAL_Delay(5);

    dev->hi2c = hi2c;
    dev->i2c_busy = 0;
    dev->pending_latch = 0;

    // 22 kHz PWM, above the audio band
    if (IS31_WriteReg(dev, IS31_REG_FREQ_CONTROL, IS31_PWM_FREQ_22K) != HAL_OK)
        return HAL_ERROR;

    // LED control registers (0x2A…): all channels on at full IMAX (OUT=1, SL=00).
    // Rext (R61 = 15k) limits IMAX to ~5 mA, safe even with every channel at 255.
    uint8_t enable_buffer[28];

    for(uint8_t i = 0; i < 28; i++)
        enable_buffer[i] = 0x01;

    if (IS31_WriteBuffer(dev, 0x2A, enable_buffer, 28) != HAL_OK)
        return HAL_ERROR;

    for(uint8_t i = 0; i < IS31_NUM_CHANNELS; i++)
        dev->pwm_buffer[i] = 0x00;

    // Leave software shutdown
    if (IS31_WriteReg(dev, IS31_REG_SHUTDOWN, 0x01) != HAL_OK)
        return HAL_ERROR;

    HAL_Delay(1);

    if (IS31_Update(dev) != HAL_OK){
        return HAL_ERROR;
    }
        
    return HAL_OK;
}

HAL_StatusTypeDef IS31_SetPWM(IS31_Handle_t *dev, uint8_t channel, uint8_t value)
{
    if(channel >= IS31_NUM_CHANNELS)
        return HAL_ERROR;

    dev->pwm_buffer[channel] = value;
    return HAL_OK;
}

// Send pwm_buffer; the I2C complete callback then latches it (pending_latch)
HAL_StatusTypeDef IS31_Update(IS31_Handle_t *dev)
{
    if(dev->i2c_busy)
        return HAL_BUSY;

    dev->pending_latch = 1;

    return IS31_WriteBuffer_IT(dev,
                               IS31_REG_PWM_BASE,
                               dev->pwm_buffer,
                               IS31_NUM_CHANNELS);
}


HAL_StatusTypeDef IS31_Clear(IS31_Handle_t *dev)
{
    for(uint8_t i = 0; i < IS31_NUM_CHANNELS; i++)
        dev->pwm_buffer[i] = 0x00;

    return IS31_Update(dev);
}

HAL_StatusTypeDef IS31_SetPWMFrequency(IS31_Handle_t *dev, uint8_t freq)
{
    return IS31_WriteReg(dev, IS31_REG_FREQ_CONTROL, freq);
}

void IS31_Enable(void){
    HAL_GPIO_WritePin(IS31_EN_PORT, IS31_EN_PIN, GPIO_PIN_SET);
    HAL_Delay(1);
}

void IS31_Disable(void){
    HAL_GPIO_WritePin(IS31_EN_PORT, IS31_EN_PIN, GPIO_PIN_RESET);
    HAL_Delay(1);
}
