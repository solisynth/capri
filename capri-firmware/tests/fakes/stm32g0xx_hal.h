// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

/*
 * Host stand-in for the STM32 HAL, just enough for the firmware modules under
 * test to compile and run on a PC. Peripherals are plain structs the tests can
 * inspect and preset; see fake_hal.c for the behaviour.
 */
#ifndef FAKE_STM32G0XX_HAL_H
#define FAKE_STM32G0XX_HAL_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef enum { HAL_OK = 0, HAL_ERROR, HAL_BUSY, HAL_TIMEOUT } HAL_StatusTypeDef;
#define HAL_MAX_DELAY 0xFFFFFFFFU

/* ---- GPIO ---------------------------------------------------------------- */
typedef enum { GPIO_PIN_RESET = 0, GPIO_PIN_SET } GPIO_PinState;

typedef struct {
    volatile uint32_t IDR;   // input levels, preset by the tests
    volatile uint32_t ODR;   // output levels, written by HAL_GPIO_WritePin
    volatile uint32_t BSRR;  // last value written (Mux_SetChannel)
} GPIO_TypeDef;

extern GPIO_TypeDef fake_gpio[6];
#define GPIOA (&fake_gpio[0])
#define GPIOB (&fake_gpio[1])
#define GPIOC (&fake_gpio[2])
#define GPIOD (&fake_gpio[3])
#define GPIOE (&fake_gpio[4])
#define GPIOF (&fake_gpio[5])

#define GPIO_PIN_0  ((uint16_t)0x0001)
#define GPIO_PIN_1  ((uint16_t)0x0002)
#define GPIO_PIN_2  ((uint16_t)0x0004)
#define GPIO_PIN_3  ((uint16_t)0x0008)
#define GPIO_PIN_4  ((uint16_t)0x0010)
#define GPIO_PIN_5  ((uint16_t)0x0020)
#define GPIO_PIN_6  ((uint16_t)0x0040)
#define GPIO_PIN_7  ((uint16_t)0x0080)
#define GPIO_PIN_8  ((uint16_t)0x0100)
#define GPIO_PIN_9  ((uint16_t)0x0200)
#define GPIO_PIN_10 ((uint16_t)0x0400)
#define GPIO_PIN_11 ((uint16_t)0x0800)
#define GPIO_PIN_12 ((uint16_t)0x1000)
#define GPIO_PIN_13 ((uint16_t)0x2000)
#define GPIO_PIN_14 ((uint16_t)0x4000)
#define GPIO_PIN_15 ((uint16_t)0x8000)

void          HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState state);
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *port, uint16_t pin);

/* ---- Interrupts ---------------------------------------------------------- */
static inline void __disable_irq(void) {}
static inline void __enable_irq(void) {}

/* ---- Tick ---------------------------------------------------------------- */
extern uint32_t fake_tick;          // ms, set by the tests
uint32_t HAL_GetTick(void);

/* ---- Timers -------------------------------------------------------------- */
typedef enum { HAL_TIM_STATE_RESET = 0, HAL_TIM_STATE_READY, HAL_TIM_STATE_BUSY } HAL_TIM_StateTypeDef;

typedef struct {
    uint32_t ARR;
    uint32_t CNT;
    uint32_t PSC;
    bool     running;
    bool     irq_enabled;
    uint32_t update_events;         // HAL_TIM_GenerateEvent(UPDATE) calls
} TIM_HandleTypeDef;

#define TIM_EVENTSOURCE_UPDATE 0x01U
#define TIM_FLAG_UPDATE        0x01U

#define __HAL_TIM_SET_AUTORELOAD(h, v) ((h)->ARR = (v))
#define __HAL_TIM_GET_AUTORELOAD(h)    ((h)->ARR)
#define __HAL_TIM_SET_COUNTER(h, v)    ((h)->CNT = (v))
#define __HAL_TIM_GET_COUNTER(h)       ((h)->CNT)
#define __HAL_TIM_SET_PRESCALER(h, v)  ((h)->PSC = (v))
#define __HAL_TIM_CLEAR_FLAG(h, f)     ((void)(h), (void)(f))

HAL_StatusTypeDef    HAL_TIM_Base_Start(TIM_HandleTypeDef *htim);
HAL_StatusTypeDef    HAL_TIM_Base_Start_IT(TIM_HandleTypeDef *htim);
HAL_StatusTypeDef    HAL_TIM_Base_Stop_IT(TIM_HandleTypeDef *htim);
HAL_TIM_StateTypeDef HAL_TIM_Base_GetState(TIM_HandleTypeDef *htim);
HAL_StatusTypeDef    HAL_TIM_GenerateEvent(TIM_HandleTypeDef *htim, uint32_t source);

/* ---- ADC (Adc_ReadChannel is faked directly, see fake_hal.c) -------------- */
typedef struct { int unused; } ADC_HandleTypeDef;
#define ADC_CHANNEL_0  0U
#define ADC_CHANNEL_1  1U
#define ADC_CHANNEL_7  7U
#define ADC_CHANNEL_8  8U
#define ADC_CHANNEL_9  9U
#define ADC_CHANNEL_10 10U
extern uint16_t fake_adc[16];       // value returned per channel

/* ---- I2C / UART (only the types are needed) ----------------------------- */
typedef struct { int unused; } I2C_HandleTypeDef;
typedef struct { int unused; } UART_HandleTypeDef;

/* ---- Flash ----------------------------------------------------------------
 * Only the NVM region is emulated (fake_flash, see fake_hal.c). Programming a
 * doubleword that isn't erased fails, like on the chip. */
#define FLASH_BASE                   0x08000000UL
#define FLASH_PAGE_SIZE              0x800U
#define FLASH_TYPEERASE_PAGES        0x00U
#define FLASH_BANK_1                 0x04U
#define FLASH_TYPEPROGRAM_DOUBLEWORD 0x01U

typedef struct {
    uint32_t TypeErase;
    uint32_t Banks;
    uint32_t Page;
    uint32_t NbPages;
} FLASH_EraseInitTypeDef;

HAL_StatusTypeDef HAL_FLASH_Unlock(void);
HAL_StatusTypeDef HAL_FLASH_Lock(void);
HAL_StatusTypeDef HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef *erase, uint32_t *page_error);
HAL_StatusTypeDef HAL_FLASH_Program(uint32_t type, uint32_t address, uint64_t data);

/* ---- Test control -------------------------------------------------------- */
void Fake_Reset(void);              // all of the above back to power-on state

#endif /* FAKE_STM32G0XX_HAL_H */
