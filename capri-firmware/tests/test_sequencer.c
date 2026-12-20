// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#include "unity.h"
#include "fake_hal.h"
#include "sequencer.c"

/* ---- Stubs for the modules sequencer.c talks to ------------------------- */
volatile bool leds_refresh;
static uint32_t s_micros;
static int      s_output_updates;

uint32_t Clock_GetMicros(void) { return s_micros; }

void Output_Update(const Output_Handle_t *handle, const Sequencer_State_t *state)
{
    (void)handle; (void)state;
    s_output_updates++;
}

/* ---- Helpers ------------------------------------------------------------- */
static Sequencer_State_t  st;
static Sequencer_Inputs_t in;

void setUp(void)
{
    Fake_Reset();
    s_micros = 0;
    s_output_updates = 0;
    leds_refresh = false;
    srand(1);
    Sequencer_Init(&st, &in);
    st.precalc_needed = true;
    Sequencer_PreCalcNextStep(&st, &in);
}

void tearDown(void) {}

// One clock edge, as the step ISR does it
static void Clock(uint32_t now_us)
{
    Sequencer_CommitStep(&st, &in, NULL, now_us);
    Sequencer_PreCalcNextStep(&st, &in);
}

// Run `n` clocks and record the CV1 / CV2 steps played
static void Run(int n, uint8_t *cv1, uint8_t *cv2)
{
    for (int i = 0; i < n; i++) {
        Clock((uint32_t)(i + 1) * 1000u);
        if (cv1) cv1[i] = st.cv1_step;
        if (cv2) cv2[i] = st.cv2_step;
    }
}

// Next step from `step`, starting in direction `dir`, for `n` calls
static void Walk(Sequencer_Mode_t mode, uint8_t step, int8_t dir, uint8_t length, int n, uint8_t *out)
{
    for (int i = 0; i < n; i++) {
        step   = Sequencer_GetNextStep(mode, step, &dir, length);
        out[i] = step;
    }
}

/* ---- Sequencer_GetNextStep ---------------------------------------------- */
static void test_normal_counts_up_and_wraps(void)
{
    uint8_t got[10];
    Walk(SEQUENCER_MODE_NORMAL, 0, 1, 8, 10, got);
    const uint8_t want[10] = {1, 2, 3, 4, 5, 6, 7, 0, 1, 2};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(want, got, 10);
}

static void test_normal_respects_every_length(void)
{
    for (uint8_t len = 1; len <= 8; len++) {
        uint8_t step = 0;
        int8_t  dir  = 1;
        for (int i = 1; i <= 20; i++) {
            step = Sequencer_GetNextStep(SEQUENCER_MODE_NORMAL, step, &dir, len);
            TEST_ASSERT_EQUAL_UINT8(i % len, step);
        }
    }
}

static void test_reverse_counts_down_and_wraps(void)
{
    uint8_t got[6];
    Walk(SEQUENCER_MODE_REVERSE, 0, 1, 4, 6, got);
    const uint8_t want[6] = {3, 2, 1, 0, 3, 2};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(want, got, 6);
}

static void test_pingpong_bounces_without_repeating_ends(void)
{
    uint8_t got[10];
    Walk(SEQUENCER_MODE_PINGPONG, 0, 1, 4, 10, got);
    const uint8_t want[10] = {1, 2, 3, 2, 1, 0, 1, 2, 3, 2};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(want, got, 10);
}

static void test_pingpong_length_2_alternates(void)
{
    uint8_t got[5];
    Walk(SEQUENCER_MODE_PINGPONG, 0, 1, 2, 5, got);
    const uint8_t want[5] = {1, 0, 1, 0, 1};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(want, got, 5);
}

static void test_random_stays_inside_length(void)
{
    for (uint8_t len = 1; len <= 8; len++) {
        int8_t  dir  = 1;
        bool    seen[8] = {false};
        for (int i = 0; i < 500; i++) {
            uint8_t step = Sequencer_GetNextStep(SEQUENCER_MODE_RANDOM, 0, &dir, len);
            TEST_ASSERT_LESS_THAN_UINT8(len, step);
            seen[step] = true;
        }
        for (uint8_t s = 0; s < len; s++) TEST_ASSERT_TRUE(seen[s]);
    }
}

static void test_length_1_always_step_0_in_every_mode(void)
{
    const Sequencer_Mode_t modes[] = {SEQUENCER_MODE_NORMAL, SEQUENCER_MODE_REVERSE,
                                      SEQUENCER_MODE_PINGPONG, SEQUENCER_MODE_RANDOM};
    for (unsigned m = 0; m < 4; m++) {
        int8_t dir = -1;
        TEST_ASSERT_EQUAL_UINT8(0, Sequencer_GetNextStep(modes[m], 0, &dir, 1));
        TEST_ASSERT_EQUAL_INT8(1, dir);
    }
}

// Length shortened below the current step: continue from the edge of the new range
static void test_step_past_end_normal_wraps_to_0(void)
{
    int8_t dir = 1;
    TEST_ASSERT_EQUAL_UINT8(0, Sequencer_GetNextStep(SEQUENCER_MODE_NORMAL, 6, &dir, 4));
}

static void test_step_past_end_reverse_goes_to_last(void)
{
    int8_t dir = 1;
    TEST_ASSERT_EQUAL_UINT8(3, Sequencer_GetNextStep(SEQUENCER_MODE_REVERSE, 6, &dir, 4));
}

static void test_step_past_end_pingpong_bounces_down(void)
{
    int8_t dir = 1;
    TEST_ASSERT_EQUAL_UINT8(3, Sequencer_GetNextStep(SEQUENCER_MODE_PINGPONG, 6, &dir, 4));
    TEST_ASSERT_EQUAL_INT8(-1, dir);
    TEST_ASSERT_EQUAL_UINT8(2, Sequencer_GetNextStep(SEQUENCER_MODE_PINGPONG, 3, &dir, 4));
}

/* ---- Commit / pre-calc ---------------------------------------------------- */
static void test_first_clock_plays_step_0_then_advances(void)
{
    uint8_t cv1[4];
    Run(4, cv1, NULL);
    const uint8_t want[4] = {0, 1, 2, 3};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(want, cv1, 4);
}

static void test_channels_run_their_own_length(void)
{
    st.length_cv1 = 8;
    st.length_cv2 = 3;
    uint8_t cv1[9], cv2[9];
    Run(9, cv1, cv2);
    const uint8_t want1[9] = {0, 1, 2, 3, 4, 5, 6, 7, 0};
    const uint8_t want2[9] = {0, 1, 2, 0, 1, 2, 0, 1, 2};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(want1, cv1, 9);
    TEST_ASSERT_EQUAL_UINT8_ARRAY(want2, cv2, 9);
}

static void test_reset_replays_step_0_on_next_clock(void)
{
    Run(5, NULL, NULL);                       // now on step 4
    in.reset1_active = true;
    Clock(10000);
    TEST_ASSERT_EQUAL_UINT8(0, st.cv1_step);
    TEST_ASSERT_FALSE(in.reset1_active);
    Clock(11000);
    TEST_ASSERT_EQUAL_UINT8(1, st.cv1_step);
    // CV2 was not reset
    TEST_ASSERT_EQUAL_UINT8(6, st.cv2_step);
}

static void test_shortening_length_after_precalc_never_plays_past_end(void)
{
    Run(6, NULL, NULL);                       // on step 5, next pre-calculated as 6
    TEST_ASSERT_EQUAL_UINT8(6, st.next_step_cv1);
    st.length_cv1 = 4;
    Clock(10000);
    TEST_ASSERT_EQUAL_UINT8(0, st.cv1_step);
}

static void test_run_low_holds_the_step(void)
{
    Run(3, NULL, NULL);                       // on step 2
    in.run_active = false;
    int updates = s_output_updates;
    Clock(10000);
    Clock(11000);
    TEST_ASSERT_EQUAL_UINT8(2, st.cv1_step);
    TEST_ASSERT_EQUAL_INT(updates, s_output_updates);
    in.run_active = true;
    Clock(12000);
    TEST_ASSERT_EQUAL_UINT8(3, st.cv1_step);
}

static void test_mode_switch_applies_from_next_precalc(void)
{
    Run(4, NULL, NULL);                       // on step 3, next is 4
    st.mode = SEQUENCER_MODE_REVERSE;
    Clock(10000);                             // already pre-calculated: 4
    TEST_ASSERT_EQUAL_UINT8(4, st.cv1_step);
    Clock(11000);
    TEST_ASSERT_EQUAL_UINT8(3, st.cv1_step);
}

static void test_precalc_is_a_noop_when_not_needed(void)
{
    st.next_step_cv1 = 5;
    st.precalc_needed = false;
    Sequencer_PreCalcNextStep(&st, &in);
    TEST_ASSERT_EQUAL_UINT8(5, st.next_step_cv1);
}

/* ---- Clock period measurement --------------------------------------------- */
static void test_period_not_measured_on_first_step(void)
{
    Clock(5000);
    TEST_ASSERT_EQUAL_UINT32(0, st.clock_period_us);
    Clock(7500);
    TEST_ASSERT_EQUAL_UINT32(2500, st.clock_period_us);
}

static void test_period_not_measured_after_reset_of_both(void)
{
    Clock(1000);
    Clock(2000);
    TEST_ASSERT_EQUAL_UINT32(1000, st.clock_period_us);
    in.reset1_active = true;
    in.reset2_active = true;
    Clock(50000);                             // long gap: not a period
    TEST_ASSERT_EQUAL_UINT32(1000, st.clock_period_us);
}

static void test_skip_period_measure_skips_once(void)
{
    Clock(1000);
    Clock(2000);
    st.skip_period_measure = true;            // set on RUN pause
    Clock(90000);
    TEST_ASSERT_EQUAL_UINT32(1000, st.clock_period_us);
    TEST_ASSERT_FALSE(st.skip_period_measure);
    Clock(91500);
    TEST_ASSERT_EQUAL_UINT32(1500, st.clock_period_us);
}

static void test_period_survives_micros_wraparound(void)
{
    Clock(0xFFFFFC18u);                       // 1000 µs before the 32-bit wrap
    Clock(0x000003E8u);                       // 1000 µs after it
    TEST_ASSERT_EQUAL_UINT32(2000, st.clock_period_us);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_normal_counts_up_and_wraps);
    RUN_TEST(test_normal_respects_every_length);
    RUN_TEST(test_reverse_counts_down_and_wraps);
    RUN_TEST(test_pingpong_bounces_without_repeating_ends);
    RUN_TEST(test_pingpong_length_2_alternates);
    RUN_TEST(test_random_stays_inside_length);
    RUN_TEST(test_length_1_always_step_0_in_every_mode);
    RUN_TEST(test_step_past_end_normal_wraps_to_0);
    RUN_TEST(test_step_past_end_reverse_goes_to_last);
    RUN_TEST(test_step_past_end_pingpong_bounces_down);
    RUN_TEST(test_first_clock_plays_step_0_then_advances);
    RUN_TEST(test_channels_run_their_own_length);
    RUN_TEST(test_reset_replays_step_0_on_next_clock);
    RUN_TEST(test_shortening_length_after_precalc_never_plays_past_end);
    RUN_TEST(test_run_low_holds_the_step);
    RUN_TEST(test_mode_switch_applies_from_next_precalc);
    RUN_TEST(test_precalc_is_a_noop_when_not_needed);
    RUN_TEST(test_period_not_measured_on_first_step);
    RUN_TEST(test_period_not_measured_after_reset_of_both);
    RUN_TEST(test_skip_period_measure_skips_once);
    RUN_TEST(test_period_survives_micros_wraparound);
    return UNITY_END();
}
