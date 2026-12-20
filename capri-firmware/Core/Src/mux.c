// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#include "mux.h"

// Enable is active low. Direct BSRR writes like Mux_SetChannel.

void Mux_Enable(const Mux_Pins_t *mux){
    mux->en_port->BSRR = (uint32_t)mux->en_pin << 16;
}

void Mux_Disable(const Mux_Pins_t *mux){
    mux->en_port->BSRR = mux->en_pin;
}