/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   This file contains the common defines of the application.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32g0xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */

/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */

/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define RESET1_IN_Pin GPIO_PIN_12
#define RESET1_IN_GPIO_Port GPIOC
#define RESET1_IN_EXTI_IRQn EXTI4_15_IRQn
#define CH1_BTN_Pin GPIO_PIN_0
#define CH1_BTN_GPIO_Port GPIOF
#define CH2_BTN_Pin GPIO_PIN_1
#define CH2_BTN_GPIO_Port GPIOF
#define RESET_BTN_Pin GPIO_PIN_0
#define RESET_BTN_GPIO_Port GPIOC
#define RESET2_IN_Pin GPIO_PIN_1
#define RESET2_IN_GPIO_Port GPIOC
#define RESET2_IN_EXTI_IRQn EXTI0_1_IRQn
#define STEP_BTN_Pin GPIO_PIN_3
#define STEP_BTN_GPIO_Port GPIOC
#define CLOCK_SPEED_SET_Pin GPIO_PIN_0
#define CLOCK_SPEED_SET_GPIO_Port GPIOA
#define PW_SETTING_CV_Pin GPIO_PIN_1
#define PW_SETTING_CV_GPIO_Port GPIOA
#define CLOCK_IN_Pin GPIO_PIN_2
#define CLOCK_IN_GPIO_Port GPIOA
#define CLOCK_IN_EXTI_IRQn EXTI2_3_IRQn
#define CLOCK_PLUG_DETECT_Pin GPIO_PIN_3
#define CLOCK_PLUG_DETECT_GPIO_Port GPIOA
#define CLOCK_OUT_Pin GPIO_PIN_4
#define CLOCK_OUT_GPIO_Port GPIOA
#define GATE2_OUT_Pin GPIO_PIN_5
#define GATE2_OUT_GPIO_Port GPIOA
#define GATE1_OUT_Pin GPIO_PIN_6
#define GATE1_OUT_GPIO_Port GPIOA
#define PW_SETTING_POT_Pin GPIO_PIN_7
#define PW_SETTING_POT_GPIO_Port GPIOA
#define CV2_OFFSET_Pin GPIO_PIN_0
#define CV2_OFFSET_GPIO_Port GPIOB
#define HW_VERSION_Pin GPIO_PIN_1
#define HW_VERSION_GPIO_Port GPIOB
#define DIR_SET_Pin GPIO_PIN_2
#define DIR_SET_GPIO_Port GPIOB
#define A2_Pin GPIO_PIN_10
#define A2_GPIO_Port GPIOB
#define B2_Pin GPIO_PIN_11
#define B2_GPIO_Port GPIOB
#define C2_Pin GPIO_PIN_12
#define C2_GPIO_Port GPIOB
#define A1_Pin GPIO_PIN_13
#define A1_GPIO_Port GPIOB
#define B1_Pin GPIO_PIN_14
#define B1_GPIO_Port GPIOB
#define C1_Pin GPIO_PIN_15
#define C1_GPIO_Port GPIOB
#define OPT2_Pin GPIO_PIN_8
#define OPT2_GPIO_Port GPIOA
#define RUN_BTN_Pin GPIO_PIN_6
#define RUN_BTN_GPIO_Port GPIOC
#define OPT1_Pin GPIO_PIN_7
#define OPT1_GPIO_Port GPIOC
#define nENABLE_MUX_Pin GPIO_PIN_8
#define nENABLE_MUX_GPIO_Port GPIOC
#define BTN_8_Pin GPIO_PIN_2
#define BTN_8_GPIO_Port GPIOD
#define BTN_7_Pin GPIO_PIN_3
#define BTN_7_GPIO_Port GPIOD
#define BTN_1_Pin GPIO_PIN_4
#define BTN_1_GPIO_Port GPIOD
#define BTN_2_Pin GPIO_PIN_5
#define BTN_2_GPIO_Port GPIOD
#define SD_LED_Pin GPIO_PIN_6
#define SD_LED_GPIO_Port GPIOD
#define BTN_3_Pin GPIO_PIN_5
#define BTN_3_GPIO_Port GPIOB
#define BTN_4_Pin GPIO_PIN_6
#define BTN_4_GPIO_Port GPIOB
#define BTN_6_Pin GPIO_PIN_7
#define BTN_6_GPIO_Port GPIOB
#define BTN_5_Pin GPIO_PIN_8
#define BTN_5_GPIO_Port GPIOB
#define RUN_IN_Pin GPIO_PIN_10
#define RUN_IN_GPIO_Port GPIOC

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */
