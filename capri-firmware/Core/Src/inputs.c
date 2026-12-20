// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#include "inputs.h"
#include "clock.h"
#include "main.h"
#include "leds.h"
#include "gate.h"

#define INPUTS_CV2_OFFSET_ADC_CHANNEL       ADC_CHANNEL_8   // PB0 CV2_OFFSET
#define INPUTS_MODE_ADC_CHANNEL   ADC_CHANNEL_10  // PB2 DIR_SET

// PW CV: jack → 100k → PA1, 68k to +3V3, 200k to GND, so ±5 V → ≈ 0 … 3.3 V
// (≈ 418 counts/V). Unplugged jack is normalled to GND and reads CV_ZERO.
// Gain 1: ±5 V = ±50 % of the pot range, so with the pot at noon the CV sweeps all of PW.
#define INPUTS_PW_CV_ZERO               2035    // reading at 0 V, calibrate per board
#define INPUTS_PW_CV_GAIN               1

// Pot + CV → gate length, piecewise linear:
//   0 … TRIG_ZONE      trigger mode
//   TRIG_ZONE … KNEE   MIN_PERMILLE … 1000 ‰ of the clock period
//   KNEE … 4095        1000 ‰ … MAX_PERMILLE (tie into the next step), must stay < 2000
#define INPUTS_PW_ADC_MAX               4095u
#define INPUTS_PW_TRIG_ZONE             123u    // ≈ 3 % of travel
#define INPUTS_PW_KNEE                  3686u   // ≈ 90 % of travel
#define INPUTS_PW_MIN_PERMILLE          10u
#define INPUTS_PW_MAX_PERMILLE          1500u

static uint16_t Inputs_AdcToGatePw(uint16_t adc);
static uint16_t Inputs_ReadPwCombined(void);

typedef struct {
    GPIO_TypeDef *port;
    uint16_t pin;
} Inputs_GateButton_t;

static const Inputs_GateButton_t gate_buttons_pins[8] = {
    {BTN_1_GPIO_Port, BTN_1_Pin},  // Step 0
    {BTN_2_GPIO_Port, BTN_2_Pin},  // Step 1
    {BTN_3_GPIO_Port, BTN_3_Pin},  // Step 2
    {BTN_4_GPIO_Port, BTN_4_Pin},  // Step 3
    {BTN_5_GPIO_Port, BTN_5_Pin},  // Step 4
    {BTN_6_GPIO_Port, BTN_6_Pin},  // Step 5
    {BTN_7_GPIO_Port, BTN_7_Pin},  // Step 6
    {BTN_8_GPIO_Port, BTN_8_Pin},  // Step 7
};

static ADC_HandleTypeDef       *s_hadc         = NULL;
static Sequencer_Inputs_t       *s_inputs        = NULL;
static Sequencer_State_t        *s_state         = NULL;
static const Output_Handle_t    *s_output_handle = NULL;
static TIM_HandleTypeDef       *s_htim_gate     = NULL;

static uint32_t last_inputs_update = 0;
static uint32_t last_buttons_update = 0;
static bool previous_button_state[8] = {0};
static uint32_t button_press_start[8] = {0};

void Inputs_Init(ADC_HandleTypeDef *hadc, Sequencer_Inputs_t *inputs, Sequencer_State_t *state,
                const Output_Handle_t *output_handle, TIM_HandleTypeDef *htim_gate)
{
    s_hadc          = hadc;
    s_inputs        = inputs;
    s_state         = state;
    s_output_handle = output_handle;
    s_htim_gate     = htim_gate;

    s_state->gate_length_permille = 500;
    Inputs_Update();
}

// Read everything once, at init
void Inputs_Update(void)
{   
    s_state->cv2_offset = Inputs_ReadCv2Offset();
    s_state->mode = Inputs_ReadMode();
    Inputs_UpdateGateButtons();
    s_inputs->run_active = Inputs_ReadRun();
}

/*
 * RUN jack low pauses: gates end, the internal clock stops and CV holds the
 * current step. High resumes where it stopped. Polled every main-loop pass;
 * the clock ISRs also sample RUN on each edge.
 */
static void Inputs_SyncRun(void)
{
    static bool run_applied = true;   // as set by Sequencer_Init
    bool run = Inputs_ReadRun();
    if (run == run_applied) return;
    run_applied = run;

    if (!run) {
        // Gate state is shared with the step and TIM16 ISRs
        __disable_irq();
        s_inputs->run_active = false;
        // Set here, not on resume: an external clock edge may commit the first step
        // after resume before this loop sees RUN go high
        s_state->skip_period_measure = true;
        Clock_PauseInternal();
        Gate_EndAll(s_state, s_htim_gate);
        __enable_irq();
        leds_refresh = true;
    } else {
        s_inputs->run_active = true;
        Clock_ResumeInternal();
    }
}

void Inputs_UpdateDebounced(void){
    Inputs_SyncRun();

    // Pots, switches, clock jack: every 100 ms
    if(Utils_IsElapsed(&last_inputs_update, 100)){
        int8_t new_offset = Inputs_ReadCv2Offset();
        if (new_offset != s_state->cv2_offset) {
            s_state->cv2_offset = new_offset;
            leds_refresh = true;
        }
        s_state->mode = Inputs_ReadMode();
        s_inputs->ext_clock_plugged = Clock_UpdateSource(s_inputs->run_active);
    }

    // Buttons and PW (to follow CV modulation): every 5 ms
    if(Utils_IsElapsed(&last_buttons_update, 5)){
        s_state->gate_length_permille = Inputs_AdcToGatePw(Inputs_ReadPwCombined());

        static bool prev_ch1_button = false;
        static bool prev_ch2_button = false;
        s_inputs->ch1_button = (HAL_GPIO_ReadPin(CH1_BTN_GPIO_Port, CH1_BTN_Pin) == GPIO_PIN_RESET);
        s_inputs->ch2_button = (HAL_GPIO_ReadPin(CH2_BTN_GPIO_Port, CH2_BTN_Pin) == GPIO_PIN_RESET);
        // Refresh on release too, or a short tap leaves the length view on screen
        if (s_inputs->ch1_button || s_inputs->ch2_button ||
            s_inputs->ch1_button != prev_ch1_button || s_inputs->ch2_button != prev_ch2_button)
            leds_refresh = true;
        prev_ch1_button = s_inputs->ch1_button;
        prev_ch2_button = s_inputs->ch2_button;

        // RUN button: start/stop on press. Ignored while the RUN jack pauses.
        static bool prev_run_btn = false;
        bool cur_run_btn = (HAL_GPIO_ReadPin(RUN_BTN_GPIO_Port, RUN_BTN_Pin) == GPIO_PIN_RESET);
        if (cur_run_btn && !prev_run_btn) {
            if (s_inputs->run_active) {
                s_state->running = !s_state->running;
                if (s_state->running && !s_inputs->ext_clock_plugged) {
                    // Internal clock: play the current step now and restart the period
                    s_state->first_step_cv1 = true;
                    s_state->first_step_cv2 = true;
                    s_state->precalc_needed = true;
                    Sequencer_PreCalcNextStep(s_state, s_inputs);
                    Clock_FireOutInternal();
                    Sequencer_CommitStep(s_state, s_inputs, s_output_handle, Clock_GetMicros());
                    Sequencer_PreCalcNextStep(s_state, s_inputs);
                    Clock_ResetCounter();
                }
                leds_refresh = true;
            }
        }
        prev_run_btn = cur_run_btn;

        // STEP button: advance one step on press
        static bool prev_step_btn = false;
        bool cur_step_btn = (HAL_GPIO_ReadPin(STEP_BTN_GPIO_Port, STEP_BTN_Pin) == GPIO_PIN_RESET);
        if (cur_step_btn && !prev_step_btn) {
            // Recalculate from the current state, then commit
            s_state->precalc_needed = true;
            Sequencer_PreCalcNextStep(s_state, s_inputs);
            Clock_FireOutManual();
            Sequencer_CommitStep(s_state, s_inputs, s_output_handle, Clock_GetMicros());
            Gate_CommitStep(s_state, s_inputs, s_htim_gate, true);
            Sequencer_PreCalcNextStep(s_state, s_inputs);
        }
        prev_step_btn = cur_step_btn;

        // RESET button: both channels back to step 0 on the next clock
        static bool prev_reset_btn = false;
        bool cur_reset_btn = (HAL_GPIO_ReadPin(RESET_BTN_GPIO_Port, RESET_BTN_Pin) == GPIO_PIN_RESET);
        if (cur_reset_btn && !prev_reset_btn) {
            s_inputs->reset1_active = true;
            s_inputs->reset2_active = true;
            leds_refresh = true;
        }
        prev_reset_btn = cur_reset_btn;

        Inputs_UpdateGateButtons();
    }
}

static uint16_t Inputs_AdcToGatePw(uint16_t adc)
{
    if (adc < INPUTS_PW_TRIG_ZONE) return GATE_LENGTH_TRIGGER;
    if (adc < INPUTS_PW_KNEE)
        return (uint16_t)(INPUTS_PW_MIN_PERMILLE
                          + (uint32_t)(adc - INPUTS_PW_TRIG_ZONE) * (1000u - INPUTS_PW_MIN_PERMILLE)
                            / (INPUTS_PW_KNEE - INPUTS_PW_TRIG_ZONE));
    return (uint16_t)(1000u
                      + (uint32_t)(adc - INPUTS_PW_KNEE) * (INPUTS_PW_MAX_PERMILLE - 1000u)
                        / (INPUTS_PW_ADC_MAX - INPUTS_PW_KNEE));
}

uint16_t Inputs_ReadPwPot(void)
{
    return Adc_ReadChannel(s_hadc, INPUTS_PW_POT_ADC_CHANNEL);
}

uint16_t Inputs_ReadPwCv(void)
{
    return Adc_ReadChannel(s_hadc, INPUTS_PW_CV_ADC_CHANNEL);
}

// Pot + scaled CV, clamped to the ADC range
static uint16_t Inputs_ReadPwCombined(void)
{
    int32_t pot = Inputs_ReadPwPot();
    int32_t cv  = ((int32_t)Inputs_ReadPwCv() - INPUTS_PW_CV_ZERO) * INPUTS_PW_CV_GAIN;
    int32_t sum = pot + cv;
    if (sum < 0) sum = 0;
    if (sum > (int32_t)INPUTS_PW_ADC_MAX) sum = INPUTS_PW_ADC_MAX;
    return (uint16_t)sum;
}


int8_t Inputs_ReadCv2Offset(void)
{
    uint16_t adc = Adc_ReadChannel(s_hadc, INPUTS_CV2_OFFSET_ADC_CHANNEL);

    /* 8-position rotary switch */
    const uint16_t thresholds[7] = {
        512, 
        1024,
        1536,
        2048,
        2660,
        3272,
        3884
    };

    if (adc < thresholds[0]) return +3;
    if (adc < thresholds[1]) return +2;
    if (adc < thresholds[2]) return +1;
    if (adc < thresholds[3]) return 0;
    if (adc < thresholds[4]) return -1;
    if (adc < thresholds[5]) return -2;
    if (adc < thresholds[6]) return -3;

    return -4;
}

Sequencer_Mode_t Inputs_ReadMode(void)
{
    uint16_t adc = Adc_ReadChannel(s_hadc, INPUTS_MODE_ADC_CHANNEL);

    /* 4-position switch: 0.77 / 1.36 / 1.94 / 2.53 V ≈ 956 / 1688 / 2409 / 3141 counts */

    if (adc < 1322) return SEQUENCER_MODE_RANDOM;
    if (adc < 2048) return SEQUENCER_MODE_PINGPONG;
    if (adc < 2775) return SEQUENCER_MODE_REVERSE;
    
    return SEQUENCER_MODE_NORMAL;
}

/*
 * Gate buttons act on release: toggle the step's gate, or with CH1 / CH2 held
 * set that channel's length to the button number.
 */
void Inputs_UpdateGateButtons(void)
{
    for (int i = 0; i < 8; i++) {
        GPIO_PinState button_state = HAL_GPIO_ReadPin(gate_buttons_pins[i].port, gate_buttons_pins[i].pin);
        bool is_pressed = (button_state == GPIO_PIN_RESET); // active low

        if (is_pressed && !previous_button_state[i]) {
            button_press_start[i] = HAL_GetTick();
        }

        if (!is_pressed && previous_button_state[i]) {
            uint32_t duration = HAL_GetTick() - button_press_start[i];

            if (duration >= INPUTS_GATE_BUTTON_DEBOUNCE_MS) {
                if (s_inputs->ch1_button && s_inputs->ch2_button) {
                    s_state->length_cv1 = (uint8_t)(i + 1);
                    s_state->length_cv2 = (uint8_t)(i + 1);
                } else if (s_inputs->ch1_button) {
                    s_state->length_cv1 = (uint8_t)(i + 1);
                } else if (s_inputs->ch2_button) {
                    s_state->length_cv2 = (uint8_t)(i + 1);
                } else {
                    s_inputs->gate_buttons[i] = !s_inputs->gate_buttons[i];
                }
                leds_refresh = true;
            }
        }

        previous_button_state[i] = is_pressed;
    }
}

// True when the RUN jack is high (input stage inverts)
bool Inputs_ReadRun(void)
{
    return (HAL_GPIO_ReadPin(RUN_IN_GPIO_Port, RUN_IN_Pin) == GPIO_PIN_RESET);
}

