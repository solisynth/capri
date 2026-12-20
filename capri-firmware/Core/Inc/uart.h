// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef __UART_H
#define __UART_H

#include "stm32g0xx_hal.h"
#include <string.h>
#include <stdio.h>

extern UART_HandleTypeDef huart1;

void Uart_Print(char *str);
void Uart_PrintLn(char *str);
void Uart_PrintUint16(uint16_t value);
void Uart_PrintBanner(void);

#endif /* __UART_H */
