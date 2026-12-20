// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef __GATE_H
#define __GATE_H

#include <stdint.h>
#include "stdbool.h"
#include "sequencer.h"
#include "stm32g0xx_hal.h"

// gate_length_permille value for trigger mode (fixed short pulse)
#define GATE_LENGTH_TRIGGER 0u

void Gate_Init(void);

// Step ISR: raises this step's gates and arms the TIM16 one-shot for their off time.
// Length > 1000 ‰ ties into the next step (no retrigger if that step has a gate).
// manual = STEP button: length is based on a fixed 100 ms period, not the measured one.
void Gate_CommitStep(Sequencer_State_t *state, const Sequencer_Inputs_t *inputs, TIM_HandleTypeDef *htim, bool manual);

// TIM16 ISR: ends every gate whose off time is reached, re-arms for the rest.
void Gate_HandleTimer(Sequencer_State_t *state, TIM_HandleTypeDef *htim);

// RUN pause: ends both gates and stops TIM16. Call with interrupts masked.
void Gate_EndAll(Sequencer_State_t *state, TIM_HandleTypeDef *htim);

#endif /* __GATE_H */
