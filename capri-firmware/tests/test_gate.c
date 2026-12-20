// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#include "unity.h"
#include "fake_hal.h"
#include "gate.c"
#include <string.h>

/* ---- Stubs for clock.c -------------------------------------------------- */
static uint32_t s_micros;
static uint32_t s_armed_us;     // last one-shot delay
static int      s_arm_count;

uint32_t Clock_GetMicros(void) { return s_micros; }

void Clock_ArmOneShotUs(TIM_HandleTypeDef *htim, uint32_t us)
{
    htim->running     = true;
    htim->irq_enabled = true;
    s_armed_us = us;
    s_arm_count++;
}

/* ---- Helpers ------------------------------------------------------------- */
static Sequencer_State_t  st;
static Sequencer_Inputs_t in;
static TIM_HandleTypeDef  tim;

// Output stage inverts: pin low = gate high
static bool Gate1High(void) { return (GATE1_PORT->ODR & GATE1_PIN) == 0; }
static bool Gate2High(void) { return (GATE2_PORT->ODR & GATE2_PIN) == 0; }

void setUp(void)
{
    Fake_Reset();
    memset(&st, 0, sizeof(st));
    memset(&in, 0, sizeof(in));
    memset(&tim, 0, sizeof(tim));
    memset(off_pending, 0, sizeof(off_pending));
    memset(off_deadline_us, 0, sizeof(off_deadline_us));
    s_micros = 0;
    s_armed_us = 0;
    s_arm_count = 0;
    for (int i = 0; i < 8; i++) in.gate_buttons[i] = true;
    st.clock_period_us      = 100000;
    st.gate_length_permille = 500;
    Gate_Init();
}

void tearDown(void) {}

// One-shot fires once its delay has passed
static void FireTimer(void)
{
    s_micros += s_armed_us;
    Gate_HandleTimer(&st, &tim);
}

/* ---- Length calculation ---------------------------------------------------- */
static void test_length_is_permille_of_period(void)
{
    TEST_ASSERT_EQUAL_UINT32(50000, Gate_CalcLengthUs(500, 100000));
    TEST_ASSERT_EQUAL_UINT32(1000, Gate_CalcLengthUs(10, 100000));
    TEST_ASSERT_EQUAL_UINT32(150000, Gate_CalcLengthUs(1500, 100000));    // tie
}

static void test_length_does_not_overflow_on_long_periods(void)
{
    // 20 s external clock at 150 %: period × permille exceeds 32 bit
    TEST_ASSERT_EQUAL_UINT32(30000000, Gate_CalcLengthUs(1500, 20000000));
}

static void test_trigger_is_1_ms_capped_at_5_percent(void)
{
    TEST_ASSERT_EQUAL_UINT32(GATE_TRIGGER_US, Gate_CalcLengthUs(GATE_LENGTH_TRIGGER, 100000));
    TEST_ASSERT_EQUAL_UINT32(500, Gate_CalcLengthUs(GATE_LENGTH_TRIGGER, 10000));
}

/* ---- Commit ---------------------------------------------------------------- */
static void test_commit_raises_both_gates_and_arms_length(void)
{
    Gate_CommitStep(&st, &in, &tim, false);
    TEST_ASSERT_TRUE(Gate1High());
    TEST_ASSERT_TRUE(Gate2High());
    TEST_ASSERT_TRUE(st.gate1_active);
    TEST_ASSERT_TRUE(st.gate2_active);
    TEST_ASSERT_EQUAL_UINT32(50000, s_armed_us);
}

static void test_gate_off_step_leaves_channel_low(void)
{
    in.gate_buttons[0] = false;
    st.cv2_offset = 1;                              // CV2 plays button 1
    Gate_CommitStep(&st, &in, &tim, false);
    TEST_ASSERT_FALSE(Gate1High());
    TEST_ASSERT_FALSE(st.gate1_active);
    TEST_ASSERT_TRUE(Gate2High());
}

static void test_no_gate_on_either_channel_touches_nothing(void)
{
    for (int i = 0; i < 8; i++) in.gate_buttons[i] = false;
    Gate_CommitStep(&st, &in, &tim, false);
    TEST_ASSERT_FALSE(Gate1High());
    TEST_ASSERT_FALSE(Gate2High());
    TEST_ASSERT_EQUAL_INT(0, s_arm_count);
}

static void test_cv2_gate_follows_offset_step(void)
{
    for (int i = 0; i < 8; i++) in.gate_buttons[i] = false;
    const struct { uint8_t step; int8_t offset; uint8_t button; } cases[] = {
        {0, +3, 3}, {6, +3, 1}, {1, -4, 5}, {0, -1, 7}, {5, 0, 5},
    };
    for (unsigned i = 0; i < 5; i++) {
        setUp();
        for (int b = 0; b < 8; b++) in.gate_buttons[b] = (b == cases[i].button);
        st.cv1_step   = (uint8_t)((cases[i].button + 1) % 8);   // CV1 gate stays off
        st.cv2_step   = cases[i].step;
        st.cv2_offset = cases[i].offset;
        Gate_CommitStep(&st, &in, &tim, false);
        TEST_ASSERT_FALSE(Gate1High());
        TEST_ASSERT_TRUE_MESSAGE(Gate2High(), "CV2 gate should follow the offset step");
    }
}

static void test_short_gate_keeps_minimum_high_time(void)
{
    st.clock_period_us      = 1000;
    st.gate_length_permille = 10;                   // 10 µs
    Gate_CommitStep(&st, &in, &tim, false);
    TEST_ASSERT_EQUAL_UINT32(GATE_MIN_HIGH_US, s_armed_us);
}

static void test_long_gate_keeps_minimum_low_time(void)
{
    st.clock_period_us      = 1000;
    st.gate_length_permille = 999;
    Gate_CommitStep(&st, &in, &tim, false);
    TEST_ASSERT_EQUAL_UINT32(1000 - GATE_MIN_LOW_US, s_armed_us);
}

static void test_audio_rate_falls_back_to_half_duty(void)
{
    st.clock_period_us      = 100;                  // 10 kHz: min high + low don't fit
    st.gate_length_permille = 900;
    Gate_CommitStep(&st, &in, &tim, false);
    TEST_ASSERT_EQUAL_UINT32(50, s_armed_us);
}

static void test_manual_step_uses_fixed_period(void)
{
    st.clock_period_us = 2000;
    Gate_CommitStep(&st, &in, &tim, true);
    TEST_ASSERT_EQUAL_UINT32(GATE_MANUAL_PERIOD_US / 2, s_armed_us);
}

static void test_unknown_period_uses_fixed_period(void)
{
    st.clock_period_us = 0;
    Gate_CommitStep(&st, &in, &tim, false);
    TEST_ASSERT_EQUAL_UINT32(GATE_MANUAL_PERIOD_US / 2, s_armed_us);
}

/* ---- Ending gates ---------------------------------------------------------- */
static void test_timer_ends_gates_at_deadline(void)
{
    Gate_CommitStep(&st, &in, &tim, false);
    FireTimer();
    TEST_ASSERT_FALSE(Gate1High());
    TEST_ASSERT_FALSE(Gate2High());
    TEST_ASSERT_FALSE(st.gate1_active);
    TEST_ASSERT_FALSE(st.gate2_active);
}

static void test_early_timer_rearms_for_the_rest(void)
{
    Gate_CommitStep(&st, &in, &tim, false);         // deadline 50000
    s_micros = 30000;
    Gate_HandleTimer(&st, &tim);
    TEST_ASSERT_TRUE(Gate1High());
    TEST_ASSERT_EQUAL_UINT32(20000, s_armed_us);
}

static void test_channels_end_separately(void)
{
    in.gate_buttons[0] = true;
    Gate_CommitStep(&st, &in, &tim, false);         // both until 50000
    // Next step: only CV2 gets a new, longer gate
    st.cv1_step = 1;
    in.gate_buttons[1] = false;
    st.cv2_offset = 0;
    st.cv2_step = 2;
    s_micros = 40000;
    st.gate_length_permille = 1500;                 // CV2 until 190000
    Gate_CommitStep(&st, &in, &tim, false);
    TEST_ASSERT_EQUAL_UINT32(10000, s_armed_us);    // earliest: CV1 at 50000
    FireTimer();
    TEST_ASSERT_FALSE(Gate1High());
    TEST_ASSERT_TRUE(Gate2High());
    TEST_ASSERT_EQUAL_UINT32(140000, s_armed_us);
    FireTimer();
    TEST_ASSERT_FALSE(Gate2High());
}

static void test_tie_stays_high_into_next_step(void)
{
    st.gate_length_permille = 1500;
    Gate_CommitStep(&st, &in, &tim, false);         // until 150000
    s_micros = 100000;                              // next step, gate on again
    Gate_CommitStep(&st, &in, &tim, false);         // until 250000
    TEST_ASSERT_TRUE(Gate1High());
    s_micros = 150000;
    Gate_HandleTimer(&st, &tim);                    // old deadline passed: still high
    TEST_ASSERT_TRUE(Gate1High());
    s_micros = 250000;
    Gate_HandleTimer(&st, &tim);
    TEST_ASSERT_FALSE(Gate1High());
}

static void test_tie_into_gate_off_step_ends_on_its_own(void)
{
    st.gate_length_permille = 1500;
    Gate_CommitStep(&st, &in, &tim, false);         // until 150000
    for (int i = 0; i < 8; i++) in.gate_buttons[i] = false;
    s_micros = 100000;
    Gate_CommitStep(&st, &in, &tim, false);
    TEST_ASSERT_TRUE(Gate1High());
    s_micros = 150000;
    Gate_HandleTimer(&st, &tim);
    TEST_ASSERT_FALSE(Gate1High());
}

static void test_deadline_across_micros_wraparound(void)
{
    s_micros = 0xFFFFFFFFu - 10000;
    Gate_CommitStep(&st, &in, &tim, false);         // ends 40000 µs after the wrap
    s_micros = 1000;
    Gate_HandleTimer(&st, &tim);
    TEST_ASSERT_TRUE(Gate1High());
    s_micros = 39999;
    Gate_HandleTimer(&st, &tim);
    TEST_ASSERT_FALSE(Gate1High());
}

static void test_end_all_drops_everything(void)
{
    st.gate_length_permille = 1500;
    Gate_CommitStep(&st, &in, &tim, false);
    Gate_EndAll(&st, &tim);
    TEST_ASSERT_FALSE(Gate1High());
    TEST_ASSERT_FALSE(Gate2High());
    TEST_ASSERT_FALSE(st.gate1_active);
    TEST_ASSERT_FALSE(tim.running);
    // A stale one-shot must not touch anything afterwards
    Gate_HandleTimer(&st, &tim);
    TEST_ASSERT_FALSE(tim.running);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_length_is_permille_of_period);
    RUN_TEST(test_length_does_not_overflow_on_long_periods);
    RUN_TEST(test_trigger_is_1_ms_capped_at_5_percent);
    RUN_TEST(test_commit_raises_both_gates_and_arms_length);
    RUN_TEST(test_gate_off_step_leaves_channel_low);
    RUN_TEST(test_no_gate_on_either_channel_touches_nothing);
    RUN_TEST(test_cv2_gate_follows_offset_step);
    RUN_TEST(test_short_gate_keeps_minimum_high_time);
    RUN_TEST(test_long_gate_keeps_minimum_low_time);
    RUN_TEST(test_audio_rate_falls_back_to_half_duty);
    RUN_TEST(test_manual_step_uses_fixed_period);
    RUN_TEST(test_unknown_period_uses_fixed_period);
    RUN_TEST(test_timer_ends_gates_at_deadline);
    RUN_TEST(test_early_timer_rearms_for_the_rest);
    RUN_TEST(test_channels_end_separately);
    RUN_TEST(test_tie_stays_high_into_next_step);
    RUN_TEST(test_tie_into_gate_off_step_ends_on_its_own);
    RUN_TEST(test_deadline_across_micros_wraparound);
    RUN_TEST(test_end_all_drops_everything);
    return UNITY_END();
}
