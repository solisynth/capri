// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef __SEQUENCER_H
#define __SEQUENCER_H

#include <stdint.h>
#include <stdlib.h>
#include "stdbool.h"
#include "uart.h"

// Defined in output.h (which includes this header)
typedef struct Output_Handle_t Output_Handle_t;


typedef enum
{
    SEQUENCER_MODE_NORMAL,
    SEQUENCER_MODE_RANDOM,
    SEQUENCER_MODE_PINGPONG,
    SEQUENCER_MODE_REVERSE
} Sequencer_Mode_t;


typedef struct {
    volatile uint8_t cv1_step;        // 0-7
    volatile uint8_t cv2_step;        // 0-7, played shifted by cv2_offset
    volatile int8_t  cv1_direction;   // ping-pong: 1 = forward, -1 = backward
    volatile int8_t  cv2_direction;
    uint8_t length_cv1;               // 1-8
    uint8_t length_cv2;               // 1-8
    int8_t cv2_offset;                // -4 to +3
    Sequencer_Mode_t mode;

    volatile uint32_t last_step_time; // ms, for LED timing
    volatile uint32_t last_step_us;   // µs, for period measurement
    volatile uint32_t clock_period_us;// last step period, 0 = unknown
    volatile uint16_t gate_length_permille; // ‰ of the period, > 1000 ties, 0 = trigger
    volatile bool skip_period_measure;// next step keeps the last period (set on RUN pause)

    bool running;                     // RUN button toggle
    volatile bool first_step_cv1;     // next clock plays the current step without advancing
    volatile bool first_step_cv2;

    bool gate1_active;
    bool gate2_active;
    bool mid_led_active;

    // Next step, pre-calculated after each commit so the clock ISR only has to apply it
    volatile uint8_t next_step_cv1;
    volatile uint8_t next_step_cv2;
    volatile int8_t  next_cv1_direction;
    volatile int8_t  next_cv2_direction;
    volatile bool    precalc_needed;

} Sequencer_State_t;

typedef struct {
    bool reset1_active;     // reset CV1 on the next clock (RESET1 jack or RESET button)
    bool reset2_active;     // reset CV2 on the next clock (RESET2 jack or RESET button)
    bool run_active;        // RUN jack high; low pauses the sequencer
    bool gate_buttons[8];   // gate on/off per step
    bool ch1_button;        // held: gate buttons set CV1 length
    bool ch2_button;        // held: gate buttons set CV2 length
    bool ext_clock_plugged;

} Sequencer_Inputs_t;


void Sequencer_Init(Sequencer_State_t *state, Sequencer_Inputs_t *inputs);

// Clock edge: applies pending resets, commits the pre-calculated step and switches CV.
// now_us = Clock_GetMicros() at the edge.
void Sequencer_CommitStep(Sequencer_State_t *state, Sequencer_Inputs_t *inputs,
                          const Output_Handle_t *handle, uint32_t now_us);

// Call after each commit, once the outputs are switched. No-op if nothing changed.
void Sequencer_PreCalcNextStep(Sequencer_State_t *state, const Sequencer_Inputs_t *inputs);

// Back to step 0; the next clock plays step 0 without advancing
void Sequencer_ApplyReset1(Sequencer_State_t *state, Sequencer_Inputs_t *inputs);
void Sequencer_ApplyReset2(Sequencer_State_t *state, Sequencer_Inputs_t *inputs);


#endif /* __SEQUENCER_H */
