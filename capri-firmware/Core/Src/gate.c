// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gate.h"
#include "main.h"
#include "clock.h"
#include "stm32g0xx_hal.h"

#define GATE1_PORT GATE1_OUT_GPIO_Port
#define GATE1_PIN  GATE1_OUT_Pin

#define GATE2_PORT GATE2_OUT_GPIO_Port
#define GATE2_PIN  GATE2_OUT_Pin

// Minimum low time before the next step, so every step retriggers
#define GATE_MIN_LOW_US 200u
// Shortest gate; shorter pulses get lost in ISR / output-stage timing
#define GATE_MIN_HIGH_US 20u
// Trigger mode pulse, capped to a fraction of the period at audio-rate clocks
#define GATE_TRIGGER_US 1000u
#define GATE_TRIGGER_MAX_PERMILLE 50u
// Reference period for STEP button presses
#define GATE_MANUAL_PERIOD_US 100000u
// Deadlines this close count as reached
#define GATE_DEADLINE_TOLERANCE_US 2

typedef struct {
    GPIO_TypeDef *port;
    uint16_t pin;
} Gate_Pin_t;

static const Gate_Pin_t gate_pins[2] = {
    {GATE1_PORT, GATE1_PIN},
    {GATE2_PORT, GATE2_PIN},
};

// Per-channel off time. Tied gates outlive their step, so the channels can end at
// different times; the one-shot is armed for the earliest.
static uint32_t off_deadline_us[2];
static bool     off_pending[2];

static void Gate_SetActive(Sequencer_State_t *state, uint8_t ch, bool active)
{
    if (ch == 0) state->gate1_active = active;
    else         state->gate2_active = active;
}

// Ends every gate whose deadline has passed, arms the one-shot for the earliest
// remaining one. Call with the one-shot stopped.
static void Gate_ServiceDeadlines(Sequencer_State_t *state, TIM_HandleTypeDef *htim)
{
    uint32_t now      = Clock_GetMicros();
    bool     armed    = false;
    int32_t  next_rem = 0;

    for (uint8_t ch = 0; ch < 2; ch++) {
        if (!off_pending[ch]) continue;
        int32_t rem = (int32_t)(off_deadline_us[ch] - now);
        if (rem <= GATE_DEADLINE_TOLERANCE_US) {
            HAL_GPIO_WritePin(gate_pins[ch].port, gate_pins[ch].pin, GPIO_PIN_SET);
            off_pending[ch] = false;
            Gate_SetActive(state, ch, false);
        } else if (!armed || rem < next_rem) {
            next_rem = rem;
            armed    = true;
        }
    }

    if (armed) Clock_ArmOneShotUs(htim, (uint32_t)next_rem);
}

static uint32_t Gate_CalcLengthUs(uint16_t permille, uint32_t period_us)
{
    if (permille == GATE_LENGTH_TRIGGER) {
        uint32_t cap_us = period_us * GATE_TRIGGER_MAX_PERMILLE / 1000u;
        return (cap_us < GATE_TRIGGER_US) ? cap_us : GATE_TRIGGER_US;
    }
    return (uint32_t)((uint64_t)period_us * permille / 1000u);
}

// Output stage inverts: GPIO_PIN_SET = gate low, GPIO_PIN_RESET = gate high
void Gate_Init(void)
{
    HAL_GPIO_WritePin(GATE1_PORT, GATE1_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(GATE2_PORT, GATE2_PIN, GPIO_PIN_SET);
}

void Gate_CommitStep(Sequencer_State_t *state, const Sequencer_Inputs_t *inputs, TIM_HandleTypeDef *htim, bool manual)
{
    uint8_t cv2_out = (uint8_t)((state->cv2_step + state->cv2_offset + 8) % 8);
    bool gate_on[2] = {
        inputs->gate_buttons[state->cv1_step],
        inputs->gate_buttons[cv2_out],
    };

    // Pins first. A gate still high from a tie stays high (no retrigger); a step
    // without a gate leaves its channel alone so a pending tie ends on its own.
    if (gate_on[0]) HAL_GPIO_WritePin(GATE1_PORT, GATE1_PIN, GPIO_PIN_RESET);
    if (gate_on[1]) HAL_GPIO_WritePin(GATE2_PORT, GATE2_PIN, GPIO_PIN_RESET);
    uint32_t t_on = Clock_GetMicros();

    if (!gate_on[0] && !gate_on[1]) return;

    // Keep the one-shot quiet while the deadlines are rewritten
    HAL_TIM_Base_Stop_IT(htim);

    // STEP button: the measured period is just button timing, use a fixed one
    bool clocked       = !manual && state->clock_period_us > 0u;
    uint32_t period_us = clocked ? state->clock_period_us : GATE_MANUAL_PERIOD_US;
    uint32_t gate_us   = Gate_CalcLengthUs(state->gate_length_permille, period_us);

    // Below 100 % keep a minimum high and low time so every step retriggers,
    // falling back to 50 % duty when both don't fit. ≥ 100 % ties, no clamping.
    if (gate_us < period_us) {
        if (period_us >= GATE_MIN_HIGH_US + GATE_MIN_LOW_US) {
            if (gate_us < GATE_MIN_HIGH_US)             gate_us = GATE_MIN_HIGH_US;
            if (gate_us > period_us - GATE_MIN_LOW_US) gate_us = period_us - GATE_MIN_LOW_US;
        } else {
            gate_us = period_us / 2u;
        }
    }

    for (uint8_t ch = 0; ch < 2; ch++) {
        if (!gate_on[ch]) continue;
        // Re-assert: the one-shot may have ended the previous gate before it was stopped
        HAL_GPIO_WritePin(gate_pins[ch].port, gate_pins[ch].pin, GPIO_PIN_RESET);
        off_deadline_us[ch] = t_on + gate_us;
        off_pending[ch]     = true;
        Gate_SetActive(state, ch, true);
    }

    Gate_ServiceDeadlines(state, htim);
}

void Gate_HandleTimer(Sequencer_State_t *state, TIM_HandleTypeDef *htim)
{
    HAL_TIM_Base_Stop_IT(htim);
    Gate_ServiceDeadlines(state, htim);
}

void Gate_EndAll(Sequencer_State_t *state, TIM_HandleTypeDef *htim)
{
    HAL_TIM_Base_Stop_IT(htim);
    for (uint8_t ch = 0; ch < 2; ch++) {
        HAL_GPIO_WritePin(gate_pins[ch].port, gate_pins[ch].pin, GPIO_PIN_SET);
        off_pending[ch] = false;
        Gate_SetActive(state, ch, false);
    }
}
