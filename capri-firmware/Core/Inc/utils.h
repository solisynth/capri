// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef __UTILS_H
#define __UTILS_H

#include "stm32g0xx_hal.h"

#include <stdint.h>
#include <stdbool.h>

/*
 * True once every interval_ms, for non-blocking periodic tasks:
 *
 *   static uint32_t last = 0;
 *   if (Utils_IsElapsed(&last, 50)) { ... every 50 ms ... }
 */
bool Utils_IsElapsed(uint32_t *last_tick, uint32_t interval_ms);


#endif /* __UTILS_H */
