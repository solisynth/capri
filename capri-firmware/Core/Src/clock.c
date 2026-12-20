// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#include "clock.h"
#include "stm32g0xx_hal_tim.h"
#include <stdint.h>

#define CLOCK_ADC_CHANNEL  ADC_CHANNEL_0  // PA0 CLOCK_SPEED_SET

static TIM_HandleTypeDef  *s_htim   = NULL;     // TIM1, internal clock
static ADC_HandleTypeDef  *s_hadc   = NULL;

static uint32_t s_ema_adc = 0;                  // smoothed tempo pot, scaled by 2^CLOCK_EMA_SHIFT
static uint32_t s_last_arr = 0;                 // last ARR written to TIM1
static uint32_t s_last_adc = 0;                 // smoothed pot reading behind s_last_arr

static bool s_external_active = false;          // CLOCK_IN plugged, TIM1 stopped

static TIM_HandleTypeDef  *s_htim_out = NULL;   // TIM17, clock-out one-shot
static TIM_HandleTypeDef  *s_htim_us = NULL;    // TIM2, µs timebase

// Last CLOCK_IN edge and measured period (µs, 0 = unknown)
static volatile bool     s_ext_has_edge  = false;
static volatile uint32_t s_ext_last_edge = 0;
static volatile uint32_t s_ext_period_us = 0;

static uint32_t Clock_AdcToArr(uint32_t adc_val)
{
    if (adc_val < CLOCK_ADC_MIN) adc_val = CLOCK_ADC_MIN;
    if (adc_val > CLOCK_ADC_MAX) adc_val = CLOCK_ADC_MAX;

    const uint32_t range = CLOCK_ADC_MAX - CLOCK_ADC_MIN;
    const uint32_t q1    = CLOCK_ADC_MIN + range / 4;
    const uint32_t q3    = CLOCK_ADC_MIN + 3UL * range / 4;

    // Interpolate in steps/min for 1/4 BPM resolution
    const uint32_t spm_min = CLOCK_BPM_MIN * CLOCK_STEPS_PER_BEAT;
    const uint32_t spm_low = CLOCK_BPM_LOW * CLOCK_STEPS_PER_BEAT;
    const uint32_t spm_mid = CLOCK_BPM_MID * CLOCK_STEPS_PER_BEAT;
    const uint32_t spm_max = CLOCK_BPM_MAX * CLOCK_STEPS_PER_BEAT;

    uint32_t steps_per_min;
    if (adc_val <= q1) {
        steps_per_min = spm_min + (adc_val - CLOCK_ADC_MIN) * (spm_low - spm_min) / (q1 - CLOCK_ADC_MIN);
    } else if (adc_val <= q3) {
        steps_per_min = spm_low + (adc_val - q1) * (spm_mid - spm_low) / (q3 - q1);
    } else {
        steps_per_min = spm_mid + (adc_val - q3) * (spm_max - spm_mid) / (CLOCK_ADC_MAX - q3);
    }

    uint32_t arr = (CLOCK_TIMER_FREQ_HZ * 60UL / steps_per_min) - 1UL;
    return (arr > 0xFFFFUL) ? 0xFFFFUL : arr;  // TIM1 ARR is 16 bit
}

// Start the filter at the current pot position and apply it to TIM1
static void Clock_SeedEma(void)
{
    uint16_t raw = Adc_ReadChannel(s_hadc, CLOCK_ADC_CHANNEL);

    s_ema_adc = (uint32_t)raw << CLOCK_EMA_SHIFT;

    s_last_adc = raw;
    s_last_arr = Clock_AdcToArr(raw);
    __HAL_TIM_SET_AUTORELOAD(s_htim, s_last_arr);
}

static bool Clock_IsExtPlugged(void)
{
    return ((CLOCK_EXT_PLUG_PORT->IDR & CLOCK_EXT_PLUG_PIN) == 0);
}

// End the clock-out pulse after `us` (extends a pulse that is still high)
static void Clock_ArmOut(uint32_t us)
{
    if (s_htim_out == NULL) return;

    Clock_ArmOneShotUs(s_htim_out, us);
}

void Clock_Init(TIM_HandleTypeDef *htim, ADC_HandleTypeDef *hadc)
{
    s_htim = htim;
    s_hadc = hadc;

    Clock_SeedEma();
    HAL_TIM_Base_Start_IT(s_htim);
}

bool Clock_UpdateSource(bool run)
{
    bool ext = Clock_IsExtPlugged();

    if (ext && !s_external_active) {
        HAL_TIM_Base_Stop_IT(s_htim);
        s_external_active = true;
    } else if (!ext && s_external_active) {
        __HAL_TIM_SET_COUNTER(s_htim, 0);
        // RUN low: stay paused until Clock_ResumeInternal()
        if (run) HAL_TIM_Base_Start_IT(s_htim);
        s_external_active = false;
    }

    return ext;
}

void Clock_PauseInternal(void)
{
    HAL_TIM_Base_Stop_IT(s_htim);
}

void Clock_ResumeInternal(void)
{
    if (!s_external_active) HAL_TIM_Base_Start_IT(s_htim);
}

void Clock_UpdatePeriod(void)
{
    if(Clock_IsExtPlugged()){
        return; // tempo pot unused
    }
    
    uint16_t raw = Adc_ReadChannel(s_hadc, CLOCK_ADC_CHANNEL);

    // Fast knob turn: jump straight to the new value instead of converging slowly
    uint32_t smoothed_current = s_ema_adc >> CLOCK_EMA_SHIFT;
    uint32_t snap_delta = (raw > smoothed_current) ? (raw - smoothed_current)
                                                    : (smoothed_current - raw);
    if (snap_delta > CLOCK_EMA_SNAP_THRESHOLD)
    {
        s_ema_adc = (uint32_t)raw << CLOCK_EMA_SHIFT;
    }

    // Integer EMA on the scaled value: ema += raw - ema / 2^SHIFT
    s_ema_adc = s_ema_adc + (uint32_t)raw - (s_ema_adc >> CLOCK_EMA_SHIFT);

    uint32_t smoothed = s_ema_adc >> CLOCK_EMA_SHIFT;

    // Hysteresis on the pot reading: at the slow end one ADC count is ~1 % of
    // the period, more than the ARR deadband below lets through
    uint32_t adc_delta = (smoothed > s_last_adc) ? (smoothed - s_last_adc)
                                                 : (s_last_adc - smoothed);
    if (adc_delta <= CLOCK_ADC_HYSTERESIS)
    {
        return;
    }

    uint32_t new_arr = Clock_AdcToArr(smoothed);

    // Deadband against ADC jitter
    uint32_t delta = (new_arr > s_last_arr) ? (new_arr - s_last_arr)
                                             : (s_last_arr - new_arr);
    if (delta > (s_last_arr >> CLOCK_ARR_DEADBAND_SHIFT))
    {
        __HAL_TIM_SET_AUTORELOAD(s_htim, new_arr);
        s_last_arr = new_arr;
        s_last_adc = smoothed;

        // Speeding up past the current count: the step is already overdue.
        // Without this the counter would run on to 0xFFFF and wrap.
        if (__HAL_TIM_GET_COUNTER(s_htim) > new_arr)
        {
            if (HAL_TIM_Base_GetState(s_htim) == HAL_TIM_STATE_BUSY)
            {
                // Running: update event clears the counter and fires the step ISR now.
                // Clearing the counter alone would stretch this step by a whole period.
                HAL_TIM_GenerateEvent(s_htim, TIM_EVENTSOURCE_UPDATE);
            }
            else
            {
                // Stopped (RUN pause): no ISR, or it would fire as an extra step on resume
                __HAL_TIM_SET_COUNTER(s_htim, 0);
            }
        }
    }
}

void Clock_InitTimebase(TIM_HandleTypeDef *htim_us)
{
    s_htim_us = htim_us;
    HAL_TIM_Base_Start(s_htim_us);  // no interrupt
}

uint32_t Clock_GetMicros(void)
{
    return (s_htim_us != NULL) ? __HAL_TIM_GET_COUNTER(s_htim_us) : 0u;
}

void Clock_ArmOneShotUs(TIM_HandleTypeDef *htim, uint32_t us)
{
    if (us < 1u)                  us = 1u;
    if (us > CLOCK_ONESHOT_MAX_US) us = CLOCK_ONESHOT_MAX_US;

    // Smallest tick (in whole µs) that fits 16 bit: 1 µs up to 65 ms, coarser above
    uint32_t us_per_tick = us / 65536u + 1u;
    uint32_t ticks       = us / us_per_tick;
    if (ticks < 1u) ticks = 1u;

    HAL_TIM_Base_Stop_IT(htim);
    __HAL_TIM_SET_PRESCALER(htim, us_per_tick * CLOCK_TIMER_TICKS_PER_US - 1u);
    __HAL_TIM_SET_AUTORELOAD(htim, ticks - 1u);
    // Update event loads PSC and clears both counters, so the delay starts exactly now
    HAL_TIM_GenerateEvent(htim, TIM_EVENTSOURCE_UPDATE);
    __HAL_TIM_CLEAR_FLAG(htim, TIM_FLAG_UPDATE);
    HAL_TIM_Base_Start_IT(htim);
}

void Clock_ResetCounter(void)
{
    __HAL_TIM_SET_COUNTER(s_htim, 0);
}

void Clock_InitOut(TIM_HandleTypeDef *htim_out)
{
    s_htim_out = htim_out;
    HAL_GPIO_WritePin(CLOCK_OUT_PORT, CLOCK_OUT_PIN, GPIO_PIN_SET);
}

void Clock_RaiseOut(void)
{
    // Output stage inverts: GPIO_PIN_RESET = jack high
    HAL_GPIO_WritePin(CLOCK_OUT_PORT, CLOCK_OUT_PIN, GPIO_PIN_RESET);
}

void Clock_ArmOutInternal(void)
{
    uint32_t period_us = (__HAL_TIM_GET_AUTORELOAD(s_htim) + 1u) * (1000000UL / CLOCK_TIMER_FREQ_HZ);
    Clock_ArmOut(period_us / CLOCK_OUT_DUTY_DIV);
}

void Clock_ArmOutExternal(void)
{
    uint32_t period_us = s_ext_period_us;
    Clock_ArmOut((period_us > 0u) ? (period_us / CLOCK_OUT_DUTY_DIV)
                                  : CLOCK_OUT_DEFAULT_US);
}

void Clock_FireOutInternal(void)
{
    Clock_RaiseOut();
    Clock_ArmOutInternal();
}

void Clock_FireOutManual(void)
{
    Clock_RaiseOut();
    Clock_ArmOut(CLOCK_OUT_MANUAL_US);
}

void Clock_MeasureExtPeriod(uint32_t now)
{
    uint32_t period = now - s_ext_last_edge;

    // First edge or too long a gap: period unknown
    s_ext_period_us = (s_ext_has_edge && period <= CLOCK_EXT_PERIOD_MAX_US) ? period : 0u;
    s_ext_last_edge = now;
    s_ext_has_edge  = true;
}

void Clock_TurnOffOut(void)
{
    HAL_GPIO_WritePin(CLOCK_OUT_PORT, CLOCK_OUT_PIN, GPIO_PIN_SET);
    // TIM17 isn't in one-pulse mode
    if (s_htim_out != NULL) HAL_TIM_Base_Stop_IT(s_htim_out);
}

