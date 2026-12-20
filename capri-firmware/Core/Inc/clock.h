// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef __CLOCK_H
#define __CLOCK_H

#include "stm32g0xx_hal.h"
#include "main.h"
#include "sequencer.h"
#include "adc.h"
#include <stdint.h>
#include <stdbool.h>
#include "uart.h"


// -----------------------------------------------------------------------------
// Timers
// -----------------------------------------------------------------------------

#define CLOCK_EXT_PLUG_PORT     CLOCK_PLUG_DETECT_GPIO_Port
#define CLOCK_EXT_PLUG_PIN      CLOCK_PLUG_DETECT_Pin

// TIM1 (internal clock) tick rate: 64 MHz / (PSC 6399 + 1)
#define CLOCK_TIMER_FREQ_HZ         10000UL

// Timer kernel clock in ticks per µs. TIM2 (PSC 63) is the free-running µs timebase.
#define CLOCK_TIMER_TICKS_PER_US    64UL

// Longest one-shot delay (16-bit PSC → ~67 s)
#define CLOCK_ONESHOT_MAX_US        (65536UL * 1024UL - 1UL)

// Longer CLOCK_IN gaps count as "period unknown" (slower than the 3 BPM minimum)
#define CLOCK_EXT_PERIOD_MAX_US     20000000UL

// -----------------------------------------------------------------------------
// Tempo pot → BPM, piecewise linear:
//   bottom 1/4:  MIN → LOW
//   middle 1/2:  LOW → MID   (fine control zone)
//   top 1/4:     MID → MAX
// BPM counts quarter notes, one step = one 16th. TIM1 ARR is 16 bit, so
// 60 * CLOCK_TIMER_FREQ_HZ / (CLOCK_BPM_MIN * CLOCK_STEPS_PER_BEAT) must stay <= 65535.
// -----------------------------------------------------------------------------
#define CLOCK_STEPS_PER_BEAT        4UL
#define CLOCK_BPM_MIN               3UL     // full CCW
#define CLOCK_BPM_LOW               90UL    // 1/4 pot
#define CLOCK_BPM_MID               150UL   // 3/4 pot
#define CLOCK_BPM_MAX               230UL   // full CW

// -----------------------------------------------------------------------------
// Tempo pot smoothing
// -----------------------------------------------------------------------------

// EMA factor alpha = 1 / 2^SHIFT; higher = smoother but slower
#define CLOCK_EMA_SHIFT             3

// Only update TIM1 when ARR changes by more than ARR >> SHIFT (8 → ~0.4 %)
#define CLOCK_ARR_DEADBAND_SHIFT    8

// Ignore smoothed pot changes of this many ADC counts or less (noise at the slow end)
#define CLOCK_ADC_HYSTERESIS        3UL

// Reseed the EMA when the raw reading jumps further than this (fast knob turns)
#define CLOCK_EMA_SNAP_THRESHOLD    200UL

// Measured pot ADC readings at full CCW / CW
#define CLOCK_ADC_MIN               90UL
#define CLOCK_ADC_MAX               4095UL

// -----------------------------------------------------------------------------
// Clock output
// -----------------------------------------------------------------------------
#define CLOCK_OUT_PORT              CLOCK_OUT_GPIO_Port
#define CLOCK_OUT_PIN               CLOCK_OUT_Pin

#define CLOCK_OUT_DUTY_DIV          4u      // pulse = period / 4 (25 % duty)
#define CLOCK_OUT_DEFAULT_US        10000u  // when the external period is unknown
#define CLOCK_OUT_MANUAL_US         25000u  // STEP button: 25 % of 100 ms

// -----------------------------------------------------------------------------
// API
// -----------------------------------------------------------------------------

void Clock_Init(TIM_HandleTypeDef *htim, ADC_HandleTypeDef *hadc);

// Start the µs timebase (TIM2). Call before Sequencer_Init.
void Clock_InitTimebase(TIM_HandleTypeDef *htim_us);

// µs timestamp, wraps every ~71 min: compare with unsigned subtraction
uint32_t Clock_GetMicros(void);

// (Re)arm a one-shot timer to interrupt after `us` µs, exact to one tick
void Clock_ArmOneShotUs(TIM_HandleTypeDef *htim, uint32_t us);

// Read the tempo pot and update the TIM1 period. Call from the main loop.
void Clock_UpdatePeriod(void);

// Start/stop TIM1 on CLOCK_IN plug/unplug, returns true while plugged.
// run = false (RUN paused): unplugging doesn't restart TIM1, Clock_ResumeInternal() does.
bool Clock_UpdateSource(bool run);

// RUN pause/resume. Pause keeps the TIM1 count, so the paused step finishes on resume.
void Clock_PauseInternal(void);
void Clock_ResumeInternal(void);

void Clock_ResetCounter(void);

// Store the clock-out timer (TIM17) and drive CLOCK_OUT low. Call right after MX_GPIO_Init.
void Clock_InitOut(TIM_HandleTypeDef *htim_out);

// Split so the edge isn't delayed by timer setup: Clock_RaiseOut() first,
// Clock_ArmOut*() after CV and gates are switched.
void Clock_RaiseOut(void);
void Clock_ArmOutInternal(void);    // 25 % of the TIM1 period
void Clock_ArmOutExternal(void);    // 25 % of the last CLOCK_IN period

// Raise + arm in one call, for the button paths
void Clock_FireOutInternal(void);
void Clock_FireOutManual(void);

// Call on every CLOCK_IN edge (even when stopped) to measure the external period
void Clock_MeasureExtPeriod(uint32_t now);

// TIM17 ISR: ends the clock-out pulse
void Clock_TurnOffOut(void);

#endif // __CLOCK_H
