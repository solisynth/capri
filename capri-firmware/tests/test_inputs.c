// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#include "unity.h"
#include "fake_hal.h"
#include "inputs.c"
#include "utils.c"
#include <string.h>

/*
 * inputs.c keeps edge-detection state in function statics that can't be reset
 * between tests. Every test must end with all buttons released and the RUN
 * jack high (see setUp).
 */

/* ---- Stubs for the modules inputs.c drives ------------------------------- */
volatile bool leds_refresh;
static int  s_precalcs, s_commits, s_gate_commits, s_gate_end_alls;
static int  s_clock_pauses, s_clock_resumes, s_clock_fire_internal, s_clock_fire_manual;
static bool s_last_gate_manual;

uint32_t Clock_GetMicros(void) { return 0; }
void Clock_PauseInternal(void)  { s_clock_pauses++; }
void Clock_ResumeInternal(void) { s_clock_resumes++; }
bool Clock_UpdateSource(bool run) { (void)run; return false; }
void Clock_FireOutInternal(void) { s_clock_fire_internal++; }
void Clock_FireOutManual(void)   { s_clock_fire_manual++; }
void Clock_ResetCounter(void) {}

void Sequencer_PreCalcNextStep(Sequencer_State_t *state, const Sequencer_Inputs_t *inputs)
{ (void)state; (void)inputs; s_precalcs++; }
void Sequencer_CommitStep(Sequencer_State_t *state, Sequencer_Inputs_t *inputs,
                          const Output_Handle_t *handle, uint32_t now_us)
{ (void)state; (void)inputs; (void)handle; (void)now_us; s_commits++; }

void Gate_CommitStep(Sequencer_State_t *state, const Sequencer_Inputs_t *inputs, TIM_HandleTypeDef *htim, bool manual)
{ (void)state; (void)inputs; (void)htim; s_gate_commits++; s_last_gate_manual = manual; }
void Gate_EndAll(Sequencer_State_t *state, TIM_HandleTypeDef *htim)
{ (void)state; (void)htim; s_gate_end_alls++; }

/* ---- Helpers ------------------------------------------------------------- */
static Sequencer_State_t  st;
static Sequencer_Inputs_t in;
static ADC_HandleTypeDef  adc;
static TIM_HandleTypeDef  tim_gate;

#define ADC_PW_POT  fake_adc[INPUTS_PW_POT_ADC_CHANNEL]
#define ADC_PW_CV   fake_adc[INPUTS_PW_CV_ADC_CHANNEL]
#define ADC_OFFSET  fake_adc[INPUTS_CV2_OFFSET_ADC_CHANNEL]
#define ADC_MODE    fake_adc[INPUTS_MODE_ADC_CHANNEL]

// All buttons and jacks are active low
static void SetLow(GPIO_TypeDef *port, uint16_t pin, bool low)
{
    if (low) port->IDR &= ~(uint32_t)pin;
    else     port->IDR |= pin;
}

static void GateButton(int i, bool pressed)
{
    SetLow(gate_buttons_pins[i].port, gate_buttons_pins[i].pin, pressed);
}

static void RunJack(bool high)  { SetLow(RUN_IN_GPIO_Port, RUN_IN_Pin, high); }
static void Ch1(bool held)      { SetLow(CH1_BTN_GPIO_Port, CH1_BTN_Pin, held); }
static void Ch2(bool held)      { SetLow(CH2_BTN_GPIO_Port, CH2_BTN_Pin, held); }

// Advance time by `ms` in 5 ms main-loop passes
static void Wait(uint32_t ms)
{
    for (uint32_t t = 0; t < ms; t += 5) {
        fake_tick += 5;
        Inputs_UpdateDebounced();
    }
}

static void Press(GPIO_TypeDef *port, uint16_t pin, uint32_t hold_ms)
{
    SetLow(port, pin, true);
    Wait(hold_ms);
    SetLow(port, pin, false);
    Wait(10);
}

static void TapGate(int i, uint32_t hold_ms)
{
    GateButton(i, true);
    Wait(hold_ms);
    GateButton(i, false);
    Wait(10);
}

void setUp(void)
{
    Fake_Reset();
    fake_tick = 1000;
    memset(&st, 0, sizeof(st));
    memset(&in, 0, sizeof(in));
    for (int i = 0; i < 8; i++) in.gate_buttons[i] = true;
    st.length_cv1 = st.length_cv2 = 8;
    st.running = true;
    in.run_active = true;
    s_precalcs = s_commits = s_gate_commits = s_gate_end_alls = 0;
    s_clock_pauses = s_clock_resumes = s_clock_fire_internal = s_clock_fire_manual = 0;
    leds_refresh = false;
    RunJack(true);
    ADC_PW_CV = INPUTS_PW_CV_ZERO;      // jack unplugged
    ADC_PW_POT = 2048;
    last_inputs_update = last_buttons_update = 0;
    Inputs_Init(&adc, &in, &st, NULL, &tim_gate);
    Wait(10);
}

void tearDown(void) {}

/* ---- Gate length from PW pot + CV ------------------------------------------- */
static void test_pw_bottom_is_trigger_mode(void)
{
    TEST_ASSERT_EQUAL_UINT16(GATE_LENGTH_TRIGGER, Inputs_AdcToGatePw(0));
    TEST_ASSERT_EQUAL_UINT16(GATE_LENGTH_TRIGGER, Inputs_AdcToGatePw(INPUTS_PW_TRIG_ZONE - 1));
    TEST_ASSERT_EQUAL_UINT16(INPUTS_PW_MIN_PERMILLE, Inputs_AdcToGatePw(INPUTS_PW_TRIG_ZONE));
}

static void test_pw_knee_is_100_percent_and_top_is_max(void)
{
    TEST_ASSERT_EQUAL_UINT16(1000, Inputs_AdcToGatePw(INPUTS_PW_KNEE));
    TEST_ASSERT_LESS_THAN_UINT16(1000, Inputs_AdcToGatePw(INPUTS_PW_KNEE - 1));
    TEST_ASSERT_EQUAL_UINT16(INPUTS_PW_MAX_PERMILLE, Inputs_AdcToGatePw(INPUTS_PW_ADC_MAX));
}

static void test_pw_curve_is_monotonic_and_below_2000(void)
{
    uint16_t prev = Inputs_AdcToGatePw(0);
    for (uint16_t adc_val = 1; adc_val <= INPUTS_PW_ADC_MAX; adc_val++) {
        uint16_t pw = Inputs_AdcToGatePw(adc_val);
        TEST_ASSERT_GREATER_OR_EQUAL_UINT16(prev, pw);
        TEST_ASSERT_LESS_THAN_UINT16(2000, pw);
        prev = pw;
    }
}

static void test_pw_unplugged_cv_leaves_pot_alone(void)
{
    ADC_PW_POT = 1234;
    TEST_ASSERT_EQUAL_UINT16(1234, Inputs_ReadPwCombined());
}

static void test_pw_cv_adds_to_pot_and_clamps(void)
{
    ADC_PW_POT = 2048;
    ADC_PW_CV  = INPUTS_PW_CV_ZERO + 500;
    TEST_ASSERT_EQUAL_UINT16(2548, Inputs_ReadPwCombined());
    ADC_PW_CV  = 4095;
    TEST_ASSERT_EQUAL_UINT16(INPUTS_PW_ADC_MAX, Inputs_ReadPwCombined());
    ADC_PW_POT = 100;
    ADC_PW_CV  = 0;
    TEST_ASSERT_EQUAL_UINT16(0, Inputs_ReadPwCombined());
}

static void test_pw_is_applied_every_pass(void)
{
    ADC_PW_POT = INPUTS_PW_KNEE;
    Wait(5);
    TEST_ASSERT_EQUAL_UINT16(1000, st.gate_length_permille);
}

/* ---- Switches ---------------------------------------------------------------- */
static void test_offset_switch_positions(void)
{
    const struct { uint16_t adc; int8_t offset; } cases[] = {
        {0, +3}, {511, +3}, {512, +2}, {1023, +2}, {1024, +1}, {1536, 0}, {2047, 0},
        {2048, -1}, {2660, -2}, {3272, -3}, {3883, -3}, {3884, -4}, {4095, -4},
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        ADC_OFFSET = cases[i].adc;
        TEST_ASSERT_EQUAL_INT8(cases[i].offset, Inputs_ReadCv2Offset());
    }
}

static void test_offset_covers_minus_4_to_plus_3(void)
{
    bool seen[8] = {false};
    int8_t prev = 4;
    for (uint32_t a = 0; a <= 4095; a++) {
        ADC_OFFSET = (uint16_t)a;
        int8_t o = Inputs_ReadCv2Offset();
        TEST_ASSERT_TRUE(o >= -4 && o <= 3);
        TEST_ASSERT_LESS_OR_EQUAL_INT8(prev, o);
        seen[o + 4] = true;
        prev = o;
    }
    for (int i = 0; i < 8; i++) TEST_ASSERT_TRUE(seen[i]);
}

// Nominal switch voltages from the comment in Inputs_ReadMode
static void test_mode_switch_positions(void)
{
    ADC_MODE = 956;  TEST_ASSERT_EQUAL(SEQUENCER_MODE_RANDOM,   Inputs_ReadMode());
    ADC_MODE = 1688; TEST_ASSERT_EQUAL(SEQUENCER_MODE_PINGPONG, Inputs_ReadMode());
    ADC_MODE = 2409; TEST_ASSERT_EQUAL(SEQUENCER_MODE_REVERSE,  Inputs_ReadMode());
    ADC_MODE = 3141; TEST_ASSERT_EQUAL(SEQUENCER_MODE_NORMAL,   Inputs_ReadMode());
}

// Resistor tolerance and ADC offset must not flip the mode
static void test_mode_positions_tolerate_200_counts(void)
{
    const uint16_t pos[4] = {956, 1688, 2409, 3141};
    for (int i = 0; i < 4; i++) {
        ADC_MODE = pos[i];
        Sequencer_Mode_t want = Inputs_ReadMode();
        for (int d = -200; d <= 200; d++) {
            ADC_MODE = (uint16_t)(pos[i] + d);
            TEST_ASSERT_EQUAL(want, Inputs_ReadMode());
        }
    }
}

/* ---- Gate buttons -------------------------------------------------------------- */
static void test_gate_button_toggles_on_release(void)
{
    GateButton(2, true);
    Wait(50);
    TEST_ASSERT_TRUE(in.gate_buttons[2]);       // not yet: acts on release
    GateButton(2, false);
    Wait(10);
    TEST_ASSERT_FALSE(in.gate_buttons[2]);
    TapGate(2, 50);
    TEST_ASSERT_TRUE(in.gate_buttons[2]);
}

static void test_gate_button_bounce_is_ignored(void)
{
    TapGate(4, 10);                             // < INPUTS_GATE_BUTTON_DEBOUNCE_MS
    TEST_ASSERT_TRUE(in.gate_buttons[4]);
}

static void test_ch1_held_sets_cv1_length(void)
{
    Ch1(true);
    Wait(10);
    TapGate(4, 50);
    Ch1(false);
    Wait(10);
    TEST_ASSERT_EQUAL_UINT8(5, st.length_cv1);
    TEST_ASSERT_EQUAL_UINT8(8, st.length_cv2);
    TEST_ASSERT_TRUE(in.gate_buttons[4]);       // gate untouched
}

static void test_ch2_held_sets_cv2_length(void)
{
    Ch2(true);
    Wait(10);
    TapGate(0, 50);
    Ch2(false);
    Wait(10);
    TEST_ASSERT_EQUAL_UINT8(8, st.length_cv1);
    TEST_ASSERT_EQUAL_UINT8(1, st.length_cv2);
}

static void test_both_held_set_both_lengths(void)
{
    Ch1(true);
    Ch2(true);
    Wait(10);
    TapGate(2, 50);
    Ch1(false);
    Ch2(false);
    Wait(10);
    TEST_ASSERT_EQUAL_UINT8(3, st.length_cv1);
    TEST_ASSERT_EQUAL_UINT8(3, st.length_cv2);
}

/* ---- Transport buttons and RUN jack --------------------------------------------- */
static void test_reset_button_resets_both_on_next_clock(void)
{
    Press(RESET_BTN_GPIO_Port, RESET_BTN_Pin, 20);
    TEST_ASSERT_TRUE(in.reset1_active);
    TEST_ASSERT_TRUE(in.reset2_active);
}

static void test_step_button_steps_once_per_press(void)
{
    Press(STEP_BTN_GPIO_Port, STEP_BTN_Pin, 100);
    TEST_ASSERT_EQUAL_INT(1, s_commits);
    TEST_ASSERT_EQUAL_INT(1, s_gate_commits);
    TEST_ASSERT_TRUE(s_last_gate_manual);
    TEST_ASSERT_EQUAL_INT(1, s_clock_fire_manual);
}

static void test_run_button_stops_and_restarts(void)
{
    Press(RUN_BTN_GPIO_Port, RUN_BTN_Pin, 20);
    TEST_ASSERT_FALSE(st.running);
    TEST_ASSERT_EQUAL_INT(0, s_commits);
    Press(RUN_BTN_GPIO_Port, RUN_BTN_Pin, 20);
    TEST_ASSERT_TRUE(st.running);
    // Internal clock: restart plays the current step at once
    TEST_ASSERT_EQUAL_INT(1, s_commits);
    TEST_ASSERT_TRUE(st.first_step_cv1);
    TEST_ASSERT_EQUAL_INT(1, s_clock_fire_internal);
}

static void test_run_button_ignored_while_run_jack_low(void)
{
    RunJack(false);
    Wait(10);
    Press(RUN_BTN_GPIO_Port, RUN_BTN_Pin, 20);
    TEST_ASSERT_TRUE(st.running);
    RunJack(true);
    Wait(10);
}

static void test_run_jack_low_pauses_and_high_resumes(void)
{
    RunJack(false);
    Wait(10);
    TEST_ASSERT_FALSE(in.run_active);
    TEST_ASSERT_TRUE(st.skip_period_measure);
    TEST_ASSERT_EQUAL_INT(1, s_clock_pauses);
    TEST_ASSERT_EQUAL_INT(1, s_gate_end_alls);
    RunJack(true);
    Wait(10);
    TEST_ASSERT_TRUE(in.run_active);
    TEST_ASSERT_EQUAL_INT(1, s_clock_resumes);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_pw_bottom_is_trigger_mode);
    RUN_TEST(test_pw_knee_is_100_percent_and_top_is_max);
    RUN_TEST(test_pw_curve_is_monotonic_and_below_2000);
    RUN_TEST(test_pw_unplugged_cv_leaves_pot_alone);
    RUN_TEST(test_pw_cv_adds_to_pot_and_clamps);
    RUN_TEST(test_pw_is_applied_every_pass);
    RUN_TEST(test_offset_switch_positions);
    RUN_TEST(test_offset_covers_minus_4_to_plus_3);
    RUN_TEST(test_mode_switch_positions);
    RUN_TEST(test_mode_positions_tolerate_200_counts);
    RUN_TEST(test_gate_button_toggles_on_release);
    RUN_TEST(test_gate_button_bounce_is_ignored);
    RUN_TEST(test_ch1_held_sets_cv1_length);
    RUN_TEST(test_ch2_held_sets_cv2_length);
    RUN_TEST(test_both_held_set_both_lengths);
    RUN_TEST(test_reset_button_resets_both_on_next_clock);
    RUN_TEST(test_step_button_steps_once_per_press);
    RUN_TEST(test_run_button_stops_and_restarts);
    RUN_TEST(test_run_button_ignored_while_run_jack_low);
    RUN_TEST(test_run_jack_low_pauses_and_high_resumes);
    return UNITY_END();
}
