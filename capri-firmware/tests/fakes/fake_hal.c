// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fake_hal.h"
#include <string.h>

GPIO_TypeDef fake_gpio[6];
uint32_t     fake_tick;
uint16_t     fake_adc[16];
uint8_t      fake_flash[FAKE_FLASH_SIZE] __attribute__((aligned(8)));
uint32_t     fake_flash_erase_count;
uint32_t     fake_flash_program_count;
bool         fake_flash_fail;

void Fake_Reset(void)
{
    memset(fake_gpio, 0, sizeof(fake_gpio));
    // Inputs idle high: buttons and jacks are active low
    for (int i = 0; i < 6; i++) fake_gpio[i].IDR = 0xFFFFU;
    fake_tick = 0;
    memset(fake_adc, 0, sizeof(fake_adc));
    memset(fake_flash, 0xFF, sizeof(fake_flash));
    fake_flash_erase_count   = 0;
    fake_flash_program_count = 0;
    fake_flash_fail          = false;
}

/* ---- GPIO ---------------------------------------------------------------- */
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState state)
{
    if (state == GPIO_PIN_SET) port->ODR |= pin;
    else                       port->ODR &= ~(uint32_t)pin;
}

GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *port, uint16_t pin)
{
    return (port->IDR & pin) ? GPIO_PIN_SET : GPIO_PIN_RESET;
}

/* ---- Tick ---------------------------------------------------------------- */
uint32_t HAL_GetTick(void) { return fake_tick; }

/* ---- Timers -------------------------------------------------------------- */
HAL_StatusTypeDef HAL_TIM_Base_Start(TIM_HandleTypeDef *htim)
{
    htim->running = true;
    return HAL_OK;
}

HAL_StatusTypeDef HAL_TIM_Base_Start_IT(TIM_HandleTypeDef *htim)
{
    htim->running     = true;
    htim->irq_enabled = true;
    return HAL_OK;
}

HAL_StatusTypeDef HAL_TIM_Base_Stop_IT(TIM_HandleTypeDef *htim)
{
    htim->running     = false;
    htim->irq_enabled = false;
    return HAL_OK;
}

HAL_TIM_StateTypeDef HAL_TIM_Base_GetState(TIM_HandleTypeDef *htim)
{
    return htim->running ? HAL_TIM_STATE_BUSY : HAL_TIM_STATE_READY;
}

HAL_StatusTypeDef HAL_TIM_GenerateEvent(TIM_HandleTypeDef *htim, uint32_t source)
{
    if (source & TIM_EVENTSOURCE_UPDATE) {
        htim->CNT = 0;
        htim->update_events++;
    }
    return HAL_OK;
}

/* ---- ADC ----------------------------------------------------------------- */
uint16_t Adc_ReadChannel(ADC_HandleTypeDef *hadc, uint32_t channel)
{
    (void)hadc;
    return (channel < 16) ? fake_adc[channel] : 0;
}

/* ---- Flash --------------------------------------------------------------- */
HAL_StatusTypeDef HAL_FLASH_Unlock(void) { return HAL_OK; }
HAL_StatusTypeDef HAL_FLASH_Lock(void)   { return HAL_OK; }

HAL_StatusTypeDef HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef *erase, uint32_t *page_error)
{
    if (fake_flash_fail) { *page_error = erase->Page; return HAL_ERROR; }
    uint32_t start = erase->Page * FLASH_PAGE_SIZE;
    uint32_t len   = erase->NbPages * FLASH_PAGE_SIZE;
    if (start + len > FAKE_FLASH_SIZE) { *page_error = erase->Page; return HAL_ERROR; }
    memset(&fake_flash[start], 0xFF, len);
    fake_flash_erase_count += erase->NbPages;
    *page_error = 0xFFFFFFFFU;
    return HAL_OK;
}

HAL_StatusTypeDef HAL_FLASH_Program(uint32_t type, uint32_t address, uint64_t data)
{
    if (fake_flash_fail || type != FLASH_TYPEPROGRAM_DOUBLEWORD) return HAL_ERROR;
    if (address < FLASH_BASE || (address & 7U) != 0U) return HAL_ERROR;
    uint32_t off = address - FLASH_BASE;
    if (off + 8U > FAKE_FLASH_SIZE) return HAL_ERROR;

    // Only an erased doubleword can be programmed
    for (int i = 0; i < 8; i++)
        if (fake_flash[off + (uint32_t)i] != 0xFF) return HAL_ERROR;

    memcpy(&fake_flash[off], &data, 8);
    fake_flash_program_count++;
    return HAL_OK;
}
