// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef __MUX_H
#define __MUX_H

#include "stm32g0xx_hal.h"
#include <stdint.h>

typedef struct
{
    GPIO_TypeDef *a_port;
    uint16_t a_pin;

    GPIO_TypeDef *b_port;
    uint16_t b_pin;

    GPIO_TypeDef *c_port;
    uint16_t c_pin;

    GPIO_TypeDef *en_port;
    uint16_t en_pin;

} Mux_Pins_t;

static inline void Mux_SetChannel(const Mux_Pins_t *mux, uint8_t channel)
{
    // Direct BSRR writes (exception to the HAL-only rule): this runs on every
    // step edge and is much faster than three HAL_GPIO_WritePin calls.
    // channel_map: step index → mux address, as routed on the PCB.
    static const uint8_t channel_map[8] = {3, 5, 7, 4, 6, 0, 1, 2};
    channel = channel_map[channel & 0x07];

    mux->a_port->BSRR = (channel & 0x01) ? mux->a_pin : (mux->a_pin << 16);
    mux->b_port->BSRR = (channel & 0x02) ? mux->b_pin : (mux->b_pin << 16);
    mux->c_port->BSRR = (channel & 0x04) ? mux->c_pin : (mux->c_pin << 16);
}

void Mux_Enable(const Mux_Pins_t *mux);
void Mux_Disable(const Mux_Pins_t *mux);

#endif /* __MUX_H */