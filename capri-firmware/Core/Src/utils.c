// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#include "utils.h"


bool Utils_IsElapsed(uint32_t *last_tick, uint32_t interval_ms)
{
    uint32_t now = HAL_GetTick();

    if ((now - *last_tick) >= interval_ms)
    {
        *last_tick = now;
        return true;
    }

    return false;
}
