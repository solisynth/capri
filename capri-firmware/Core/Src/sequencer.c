// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#include "sequencer.h"
#include "clock.h"
#include "leds.h"
#include "output.h"

/*
 * Step after `step` in a sequence of `length` steps. `dir` is the ping-pong
 * direction, updated in place. `step` past the end (length just shortened)
 * continues from the edge of the new range.
 */
static uint8_t Sequencer_GetNextStep(Sequencer_Mode_t mode, uint8_t step, int8_t *dir, uint8_t length)
{
    if (length <= 1) {
        *dir = 1;
        return 0;
    }

    switch (mode) {
        case SEQUENCER_MODE_NORMAL:
            return (step + 1 >= length) ? 0 : (uint8_t)(step + 1);
        case SEQUENCER_MODE_REVERSE:
            return (step == 0 || step >= length) ? (uint8_t)(length - 1) : (uint8_t)(step - 1);
        case SEQUENCER_MODE_PINGPONG:
            if (step >= length) {
                // Bounce back down from the new end
                *dir = -1;
                return (uint8_t)(length - 1);
            }
            if (*dir == 1 && step == length - 1)
                *dir = -1;
            else if (*dir == -1 && step == 0)
                *dir = 1;
            return (uint8_t)((int8_t)step + *dir);
        case SEQUENCER_MODE_RANDOM:
        default:
            return (uint8_t)(rand() % length);
    }
}

void Sequencer_Init(Sequencer_State_t *state, Sequencer_Inputs_t *inputs)
{
    state->cv1_step       = 0;
    state->cv2_step       = 0;
    state->cv1_direction  = 1;
    state->cv2_direction  = 1;
    state->length_cv1     = 8;
    state->length_cv2     = 8;
    state->cv2_offset     = 3;
    state->mode           = SEQUENCER_MODE_NORMAL;

    state->last_step_time  = HAL_GetTick();
    state->last_step_us    = Clock_GetMicros();
    state->clock_period_us = 0;
    state->gate_length_permille = 500;
    state->skip_period_measure = false;
    state->running         = true;
    state->first_step_cv1  = true;
    state->first_step_cv2  = true;
    state->gate1_active    = false;
    state->gate2_active    = false;
    state->mid_led_active  = false;

    state->next_step_cv1      = 0;
    state->next_step_cv2      = 0;
    state->next_cv1_direction = 1;
    state->next_cv2_direction = 1;
    state->precalc_needed     = false;

    inputs->reset1_active     = false;
    inputs->reset2_active     = false;
    inputs->run_active        = true;
    for (int i = 0; i < 8; i++)
        inputs->gate_buttons[i] = true;
    inputs->ch1_button        = false;
    inputs->ch2_button        = false;
    inputs->ext_clock_plugged = false;
}


void Sequencer_ApplyReset1(Sequencer_State_t *state, Sequencer_Inputs_t *inputs)
{
    state->cv1_step           = 0;
    state->cv1_direction      = 1;
    state->first_step_cv1     = true;
    state->next_step_cv1      = 0;
    state->next_cv1_direction = 1;
    inputs->reset1_active     = false;
    leds_refresh            = true;
}

void Sequencer_ApplyReset2(Sequencer_State_t *state, Sequencer_Inputs_t *inputs)
{
    state->cv2_step           = 0;
    state->cv2_direction      = 1;
    state->first_step_cv2     = true;
    state->next_step_cv2      = 0;
    state->next_cv2_direction = 1;
    inputs->reset2_active     = false;
    leds_refresh            = true;
}


void Sequencer_CommitStep(Sequencer_State_t *state, Sequencer_Inputs_t *inputs,
                          const Output_Handle_t *handle, uint32_t now_us)
{
    // Pending resets take effect on this step
    if (inputs->reset1_active) Sequencer_ApplyReset1(state, inputs);
    if (inputs->reset2_active) Sequencer_ApplyReset2(state, inputs);

    if (!inputs->run_active) return;

    // Length shortened since the pre-calc: recompute, or a step past the new end plays
    if (state->next_step_cv1 >= state->length_cv1) {
        int8_t dir = state->cv1_direction;
        state->next_step_cv1      = Sequencer_GetNextStep(state->mode, state->cv1_step, &dir, state->length_cv1);
        state->next_cv1_direction = dir;
    }
    if (state->next_step_cv2 >= state->length_cv2) {
        int8_t dir = state->cv2_direction;
        state->next_step_cv2      = Sequencer_GetNextStep(state->mode, state->cv2_step, &dir, state->length_cv2);
        state->next_cv2_direction = dir;
    }

    state->cv1_step      = state->next_step_cv1;
    state->cv2_step      = state->next_step_cv2;
    state->cv1_direction = state->next_cv1_direction;
    state->cv2_direction = state->next_cv2_direction;

    // Switch CV first, the rest must not delay the edge
    Output_Update(handle, state);

    bool first_cv1 = state->first_step_cv1;
    bool first_cv2 = state->first_step_cv2;
    state->first_step_cv1 = false;
    state->first_step_cv2 = false;

    // No period measurement after a start/reset or a RUN pause: the gap since
    // the last step isn't a clock period
    if (!(first_cv1 && first_cv2) && !state->skip_period_measure)
        state->clock_period_us = now_us - state->last_step_us;
    state->skip_period_measure = false;
    state->last_step_us   = now_us;
    state->last_step_time = HAL_GetTick();

    leds_refresh        = true;
    state->precalc_needed = true;
}


void Sequencer_PreCalcNextStep(Sequencer_State_t *state, const Sequencer_Inputs_t *inputs)
{
    if (!state->precalc_needed) return;
    state->precalc_needed = false;

    // first_step set: the next clock replays the current step
    int8_t dir;

    if (state->first_step_cv1) {
        state->next_step_cv1      = state->cv1_step;
        state->next_cv1_direction = state->cv1_direction;
    } else {
        dir = state->cv1_direction;
        state->next_step_cv1      = Sequencer_GetNextStep(state->mode, state->cv1_step, &dir, state->length_cv1);
        state->next_cv1_direction = dir;
    }

    if (state->first_step_cv2) {
        state->next_step_cv2      = state->cv2_step;
        state->next_cv2_direction = state->cv2_direction;
    } else {
        dir = state->cv2_direction;
        state->next_step_cv2      = Sequencer_GetNextStep(state->mode, state->cv2_step, &dir, state->length_cv2);
        state->next_cv2_direction = dir;
    }
}
