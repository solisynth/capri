// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#include "unity.h"
#include "fake_hal.h"
#include "clock.c"

static TIM_HandleTypeDef  tim1, tim_out, tim_us;
static ADC_HandleTypeDef  adc;

#define POT fake_adc[CLOCK_ADC_CHANNEL]

static void SetPlugged(bool plugged)
{
    // Plug detect is active low
    if (plugged) CLOCK_EXT_PLUG_PORT->IDR &= ~(uint32_t)CLOCK_EXT_PLUG_PIN;
    else         CLOCK_EXT_PLUG_PORT->IDR |= CLOCK_EXT_PLUG_PIN;
}

// Steps per minute the timer runs at for a given ARR
static uint32_t ArrToStepsPerMin(uint32_t arr)
{
    return (uint32_t)((CLOCK_TIMER_FREQ_HZ * 60UL + (arr + 1) / 2) / (arr + 1));
}

void setUp(void)
{
    Fake_Reset();
    memset(&tim1, 0, sizeof(tim1));
    memset(&tim_out, 0, sizeof(tim_out));
    memset(&tim_us, 0, sizeof(tim_us));
    s_external_active = false;
    s_ext_has_edge    = false;
    s_ext_last_edge   = 0;
    s_ext_period_us   = 0;
    s_htim_out        = NULL;
    s_htim_us         = NULL;
}

void tearDown(void) {}

/* ---- Tempo curve ----------------------------------------------------------- */
static void test_tempo_curve_hits_the_documented_bpm(void)
{
    const uint32_t range = CLOCK_ADC_MAX - CLOCK_ADC_MIN;
    struct { uint32_t adc, bpm; } points[] = {
        {CLOCK_ADC_MIN,                     CLOCK_BPM_MIN},
        {CLOCK_ADC_MIN + range / 4,         CLOCK_BPM_LOW},
        {CLOCK_ADC_MIN + 3UL * range / 4,   CLOCK_BPM_MID},
        {CLOCK_ADC_MAX,                     CLOCK_BPM_MAX},
    };
    for (unsigned i = 0; i < 4; i++) {
        uint32_t spm = ArrToStepsPerMin(Clock_AdcToArr(points[i].adc));
        TEST_ASSERT_UINT32_WITHIN(1, points[i].bpm * CLOCK_STEPS_PER_BEAT, spm);
    }
}

static void test_tempo_curve_clamps_outside_the_pot_range(void)
{
    TEST_ASSERT_EQUAL_UINT32(Clock_AdcToArr(CLOCK_ADC_MIN), Clock_AdcToArr(0));
    TEST_ASSERT_EQUAL_UINT32(Clock_AdcToArr(CLOCK_ADC_MAX), Clock_AdcToArr(0xFFFF));
}

static void test_tempo_curve_is_monotonic_and_fits_16_bit(void)
{
    uint32_t prev = Clock_AdcToArr(0);
    for (uint32_t adc = 1; adc <= 4095; adc++) {
        uint32_t arr = Clock_AdcToArr(adc);
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(prev, arr);     // faster or equal
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(0xFFFF, arr);
        TEST_ASSERT_GREATER_THAN_UINT32(0, arr);
        prev = arr;
    }
}

/* ---- Pot tracking ---------------------------------------------------------- */
static void Init(uint16_t pot)
{
    POT = pot;
    Clock_Init(&tim1, &adc);
}

static void Poll(int n)
{
    for (int i = 0; i < n; i++) Clock_UpdatePeriod();
}

static void test_init_applies_pot_and_starts_timer(void)
{
    Init(2000);
    TEST_ASSERT_EQUAL_UINT32(Clock_AdcToArr(2000), tim1.ARR);
    TEST_ASSERT_TRUE(tim1.running);
    TEST_ASSERT_TRUE(tim1.irq_enabled);
}

// Regression: ADC noise at the slow end used to retune TIM1 constantly
static void test_noise_at_slow_end_does_not_retune(void)
{
    // Centre where the tempo steps between two values, so any drift would retune
    const uint16_t centre = CLOCK_ADC_MIN + 3;
    TEST_ASSERT_NOT_EQUAL(Clock_AdcToArr(centre - 1), Clock_AdcToArr(centre));
    Init(centre);
    uint32_t arr = tim1.ARR;
    // Slow drift of ±3 counts: each value held long enough for the filter to follow
    const int8_t drift[] = {0, -3, 2, -1, 3, -2, 1, -3, 3, 0};
    for (unsigned d = 0; d < sizeof(drift); d++) {
        POT = (uint16_t)(centre + drift[d]);
        for (int i = 0; i < 40; i++) {
            Clock_UpdatePeriod();
            TEST_ASSERT_EQUAL_UINT32(arr, tim1.ARR);
        }
    }
}

static void test_slow_turn_is_followed(void)
{
    Init(1000);
    POT = 1100;
    Poll(50);
    // Settles within the hysteresis of the target
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(Clock_AdcToArr(1100 - CLOCK_ADC_HYSTERESIS), tim1.ARR);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(Clock_AdcToArr(1100), tim1.ARR);
}

static void test_fast_turn_snaps_immediately(void)
{
    Init(500);
    POT = 3500;
    Clock_UpdatePeriod();
    TEST_ASSERT_EQUAL_UINT32(Clock_AdcToArr(3500), tim1.ARR);
}

// Regression: speeding up past the current count must fire the step now,
// not stretch it by a whole period
static void test_speedup_past_count_fires_step_when_running(void)
{
    Init(CLOCK_ADC_MIN);
    tim1.CNT = 40000;
    POT = 3500;
    Clock_UpdatePeriod();
    TEST_ASSERT_EQUAL_UINT32(1, tim1.update_events);
    TEST_ASSERT_EQUAL_UINT32(0, tim1.CNT);
}

static void test_speedup_past_count_only_clears_counter_when_paused(void)
{
    Init(CLOCK_ADC_MIN);
    Clock_PauseInternal();
    tim1.CNT = 40000;
    POT = 3500;
    Clock_UpdatePeriod();
    TEST_ASSERT_EQUAL_UINT32(0, tim1.update_events);   // would be an extra step on resume
    TEST_ASSERT_EQUAL_UINT32(0, tim1.CNT);
}

static void test_speedup_below_count_leaves_timer_alone(void)
{
    Init(CLOCK_ADC_MIN);
    tim1.CNT = 10;
    POT = 3500;
    Clock_UpdatePeriod();
    TEST_ASSERT_EQUAL_UINT32(0, tim1.update_events);
    TEST_ASSERT_EQUAL_UINT32(10, tim1.CNT);
}

static void test_pot_ignored_while_external_clock_plugged(void)
{
    Init(1000);
    uint32_t arr = tim1.ARR;
    SetPlugged(true);
    POT = 3500;
    Poll(10);
    TEST_ASSERT_EQUAL_UINT32(arr, tim1.ARR);
}

/* ---- Clock source ---------------------------------------------------------- */
static void test_plugging_external_clock_stops_internal(void)
{
    Init(1000);
    SetPlugged(true);
    TEST_ASSERT_TRUE(Clock_UpdateSource(true));
    TEST_ASSERT_FALSE(tim1.running);
    Clock_ResumeInternal();                     // RUN going high must not restart it
    TEST_ASSERT_FALSE(tim1.running);
}

static void test_unplugging_restarts_internal_from_zero(void)
{
    Init(1000);
    SetPlugged(true);
    Clock_UpdateSource(true);
    tim1.CNT = 123;
    SetPlugged(false);
    TEST_ASSERT_FALSE(Clock_UpdateSource(true));
    TEST_ASSERT_TRUE(tim1.running);
    TEST_ASSERT_EQUAL_UINT32(0, tim1.CNT);
}

static void test_unplugging_while_run_low_stays_paused(void)
{
    Init(1000);
    SetPlugged(true);
    Clock_UpdateSource(false);
    SetPlugged(false);
    Clock_UpdateSource(false);
    TEST_ASSERT_FALSE(tim1.running);
    Clock_ResumeInternal();
    TEST_ASSERT_TRUE(tim1.running);
}

/* ---- External period ----------------------------------------------------- */
static void test_ext_period_unknown_until_second_edge(void)
{
    Clock_MeasureExtPeriod(1000);
    TEST_ASSERT_EQUAL_UINT32(0, s_ext_period_us);
    Clock_MeasureExtPeriod(126000);
    TEST_ASSERT_EQUAL_UINT32(125000, s_ext_period_us);
}

static void test_ext_period_unknown_after_long_gap(void)
{
    Clock_MeasureExtPeriod(0);
    Clock_MeasureExtPeriod(100000);
    Clock_MeasureExtPeriod(100000 + CLOCK_EXT_PERIOD_MAX_US + 1);
    TEST_ASSERT_EQUAL_UINT32(0, s_ext_period_us);
}

static void test_ext_period_survives_micros_wraparound(void)
{
    Clock_MeasureExtPeriod(0xFFFFFF00u);
    Clock_MeasureExtPeriod(0x00000100u);
    TEST_ASSERT_EQUAL_UINT32(0x200, s_ext_period_us);
}

/* ---- One-shot timing ----------------------------------------------------- */
// Delay the one-shot produces, in µs
static uint32_t OneShotUs(const TIM_HandleTypeDef *h)
{
    return (h->PSC + 1) / CLOCK_TIMER_TICKS_PER_US * (h->ARR + 1);
}

static void test_oneshot_is_exact_up_to_65_ms(void)
{
    const uint32_t delays[] = {1, 20, 1000, 25000, 65535};
    for (unsigned i = 0; i < 5; i++) {
        Clock_ArmOneShotUs(&tim_out, delays[i]);
        TEST_ASSERT_EQUAL_UINT32(CLOCK_TIMER_TICKS_PER_US - 1, tim_out.PSC);
        TEST_ASSERT_EQUAL_UINT32(delays[i], OneShotUs(&tim_out));
        TEST_ASSERT_TRUE(tim_out.irq_enabled);
    }
}

static void test_oneshot_long_delays_fit_16_bit_within_a_tick(void)
{
    const uint32_t delays[] = {65536, 100000, 1000000, 20000000, CLOCK_ONESHOT_MAX_US};
    for (unsigned i = 0; i < 5; i++) {
        Clock_ArmOneShotUs(&tim_out, delays[i]);
        uint32_t us_per_tick = (tim_out.PSC + 1) / CLOCK_TIMER_TICKS_PER_US;
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(0xFFFF, tim_out.ARR);
        TEST_ASSERT_LESS_OR_EQUAL_UINT32(0xFFFF, tim_out.PSC);
        TEST_ASSERT_UINT32_WITHIN(us_per_tick, delays[i], OneShotUs(&tim_out));
    }
}

static void test_oneshot_clamps_zero_to_one_us(void)
{
    Clock_ArmOneShotUs(&tim_out, 0);
    TEST_ASSERT_EQUAL_UINT32(1, OneShotUs(&tim_out));
}

static void test_oneshot_resets_counter_on_arm(void)
{
    tim_out.CNT = 999;
    Clock_ArmOneShotUs(&tim_out, 5000);
    TEST_ASSERT_EQUAL_UINT32(0, tim_out.CNT);
}

/* ---- Clock out ------------------------------------------------------------- */
static void test_clock_out_internal_is_quarter_period(void)
{
    Init(2000);
    Clock_InitOut(&tim_out);
    Clock_FireOutInternal();
    uint32_t period_us = (tim1.ARR + 1) * (1000000UL / CLOCK_TIMER_FREQ_HZ);
    TEST_ASSERT_UINT32_WITHIN(1, period_us / 4, OneShotUs(&tim_out));
    // Output stage inverts: pin low = jack high
    TEST_ASSERT_EQUAL(0, CLOCK_OUT_PORT->ODR & CLOCK_OUT_PIN);
}

static void test_clock_out_external_quarter_period_or_default(void)
{
    Clock_InitOut(&tim_out);
    Clock_ArmOutExternal();
    TEST_ASSERT_EQUAL_UINT32(CLOCK_OUT_DEFAULT_US, OneShotUs(&tim_out));
    Clock_MeasureExtPeriod(0);
    Clock_MeasureExtPeriod(40000);
    Clock_ArmOutExternal();
    TEST_ASSERT_EQUAL_UINT32(10000, OneShotUs(&tim_out));
}

static void test_clock_out_off_sets_pin_and_stops_timer(void)
{
    Clock_InitOut(&tim_out);
    Clock_FireOutManual();
    TEST_ASSERT_EQUAL_UINT32(CLOCK_OUT_MANUAL_US, OneShotUs(&tim_out));
    Clock_TurnOffOut();
    TEST_ASSERT_NOT_EQUAL(0, CLOCK_OUT_PORT->ODR & CLOCK_OUT_PIN);
    TEST_ASSERT_FALSE(tim_out.running);
}

static void test_micros_reads_timebase(void)
{
    TEST_ASSERT_EQUAL_UINT32(0, Clock_GetMicros());   // before init
    Clock_InitTimebase(&tim_us);
    tim_us.CNT = 4242;
    TEST_ASSERT_EQUAL_UINT32(4242, Clock_GetMicros());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_tempo_curve_hits_the_documented_bpm);
    RUN_TEST(test_tempo_curve_clamps_outside_the_pot_range);
    RUN_TEST(test_tempo_curve_is_monotonic_and_fits_16_bit);
    RUN_TEST(test_init_applies_pot_and_starts_timer);
    RUN_TEST(test_noise_at_slow_end_does_not_retune);
    RUN_TEST(test_slow_turn_is_followed);
    RUN_TEST(test_fast_turn_snaps_immediately);
    RUN_TEST(test_speedup_past_count_fires_step_when_running);
    RUN_TEST(test_speedup_past_count_only_clears_counter_when_paused);
    RUN_TEST(test_speedup_below_count_leaves_timer_alone);
    RUN_TEST(test_pot_ignored_while_external_clock_plugged);
    RUN_TEST(test_plugging_external_clock_stops_internal);
    RUN_TEST(test_unplugging_restarts_internal_from_zero);
    RUN_TEST(test_unplugging_while_run_low_stays_paused);
    RUN_TEST(test_ext_period_unknown_until_second_edge);
    RUN_TEST(test_ext_period_unknown_after_long_gap);
    RUN_TEST(test_ext_period_survives_micros_wraparound);
    RUN_TEST(test_oneshot_is_exact_up_to_65_ms);
    RUN_TEST(test_oneshot_long_delays_fit_16_bit_within_a_tick);
    RUN_TEST(test_oneshot_clamps_zero_to_one_us);
    RUN_TEST(test_oneshot_resets_counter_on_arm);
    RUN_TEST(test_clock_out_internal_is_quarter_period);
    RUN_TEST(test_clock_out_external_quarter_period_or_default);
    RUN_TEST(test_clock_out_off_sets_pin_and_stops_timer);
    RUN_TEST(test_micros_reads_timebase);
    return UNITY_END();
}
