// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#include "leds.h"
#include "inputs.h"
#include "clock.h"
#include <math.h>


volatile bool leds_refresh = false;
uint8_t leds_maxBrightness = LEDS_BRIGHTNESS_DEFAULT;
uint8_t leds_fadeStartOffset = 34;  // tuned by eye

// Driver channel per step
static const uint8_t red_channels[8] = {
    LEDS_CH1_RED, LEDS_CH2_RED, LEDS_CH3_RED, LEDS_CH4_RED, 
    LEDS_CH5_RED, LEDS_CH6_RED, LEDS_CH7_RED, LEDS_CH8_RED
};

static const uint8_t green_channels[8] = {
    LEDS_CH1_GREEN, LEDS_CH2_GREEN, LEDS_CH3_GREEN, LEDS_CH4_GREEN, 
    LEDS_CH5_GREEN, LEDS_CH6_GREEN, LEDS_CH7_GREEN, LEDS_CH8_GREEN
};

static const uint8_t orange_channels[8] = {
    LEDS_CH1_ORANGE, LEDS_CH2_ORANGE, LEDS_CH3_ORANGE, LEDS_CH4_ORANGE, 
    LEDS_CH5_ORANGE, LEDS_CH6_ORANGE, LEDS_CH7_ORANGE, LEDS_CH8_ORANGE
};

// Brightness of the fast-clock fade view, 0 = normal view
static uint8_t Leds_GetStepFade(const Sequencer_State_t *sequencer_state)
{
    static bool fading = false;
    const uint32_t exit_period_us  = 1000000UL / LEDS_FADE_EXIT_HZ;
    const uint32_t enter_period_us = 1000000UL / LEDS_FADE_ENTER_HZ;

    // Read last_step_us before now, so a step ISR in between can't make it wrap
    uint32_t last_step_us = sequencer_state->last_step_us;
    uint32_t period_us    = sequencer_state->clock_period_us;
    uint32_t since_step   = Clock_GetMicros() - last_step_us;

    // Clock stopped or slowed down: leave without waiting for a new period
    if (period_us == 0u || since_step > exit_period_us || period_us > exit_period_us)
        fading = false;
    else if (period_us < enter_period_us)
        fading = true;

    if (!fading) return 0;

    // Clamped to 1, not 0: 0 means normal display
    uint8_t start = (leds_maxBrightness > leds_fadeStartOffset) ? (uint8_t)(leds_maxBrightness - leds_fadeStartOffset) : 1u;

    // Per octave of step rate, squared for perceived brightness
    float t = log2f(1000000.0f / ((float)period_us * (float)LEDS_FADE_ENTER_HZ))
            / log2f((float)LEDS_FADE_FULL_HZ / (float)LEDS_FADE_ENTER_HZ);
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;

    return (uint8_t)(start + (uint32_t)(t * t * (float)(leds_maxBrightness - start) + 0.5f));
}

// Scale by a colour-balance %; a lit LED stays at least 1
static uint8_t Leds_ScaleBrightness(uint8_t value, uint8_t pct)
{
    uint8_t scaled = (uint8_t)((uint16_t)value * pct / 100u);
    return (value && !scaled) ? 1u : scaled;
}

// Boot brightness setup: alternating green/red plus all orange
void Leds_ShowBrightnessSetup(IS31_Handle_t *led_driver, uint8_t brightness)
{
    uint8_t orange = Leds_ScaleBrightness(brightness, LEDS_ORANGE_BRIGHTNESS_PCT);
    uint8_t green  = Leds_ScaleBrightness(brightness, LEDS_GREEN_BRIGHTNESS_PCT);
    uint8_t red    = Leds_ScaleBrightness(brightness, LEDS_RED_BRIGHTNESS_PCT);

    for (int i = 0; i < 8; i++) {
        IS31_SetPWM(led_driver, orange_channels[i], orange);
        IS31_SetPWM(led_driver, green_channels[i],  (i % 2 == 0) ? green : 0);
        IS31_SetPWM(led_driver, red_channels[i],    (i % 2 == 1) ? red : 0);
    }
    while (led_driver->i2c_busy) {}
    IS31_Update(led_driver);
}

// Redraw on leds_refresh, at most every 20 ms
void Leds_Update(IS31_Handle_t *led_driver, Sequencer_State_t *sequencer_state, Sequencer_Inputs_t *inputs){
    static uint32_t last_update = 0;
    static bool prev_gate1 = false;
    static bool prev_gate2 = false;
    static bool prev_mid = false;
    static uint8_t prev_fade = 0;

    // Mid LED: lit for the first half of each step
    uint32_t clock_period_ms = sequencer_state->clock_period_us / 1000u;
    if (clock_period_ms > 0)
        sequencer_state->mid_led_active =
            (HAL_GetTick() - sequencer_state->last_step_time) < (clock_period_ms / 2u);
    else
        sequencer_state->mid_led_active = false;

    if (sequencer_state->gate1_active != prev_gate1 ||
        sequencer_state->gate2_active != prev_gate2 ||
        sequencer_state->mid_led_active != prev_mid) {
        prev_gate1 = sequencer_state->gate1_active;
        prev_gate2 = sequencer_state->gate2_active;
        prev_mid   = sequencer_state->mid_led_active;
        leds_refresh = true;
    }

    // Leaving the fade view on clock stop has no step to trigger a refresh
    uint8_t fade = Leds_GetStepFade(sequencer_state);
    if (fade != prev_fade) {
        prev_fade = fade;
        leds_refresh = true;
    }

    bool length_mode = inputs->ch1_button || inputs->ch2_button;
    if(!leds_refresh && !length_mode) return;

    uint32_t current_time = HAL_GetTick();

    if(current_time - last_update < 20) return;

    last_update = current_time;

    leds_refresh = false;

    // Fade view: does each gate fire anywhere in the sequence
    bool gate1_in_seq = false;
    bool gate2_in_seq = false;

    for(int i=0; i<8; i++){
        uint8_t green_brightness, red_brightness;

        if (length_mode) {
            green_brightness = (inputs->ch1_button && i < sequencer_state->length_cv1) ? leds_maxBrightness : 0;
            red_brightness   = (inputs->ch2_button && i < sequencer_state->length_cv2) ? leds_maxBrightness : 0;
        } else if (fade) {
            // Every step in the sequence; CV2 shown shifted by cv2_offset
            bool cv1_in_seq = i < sequencer_state->length_cv1;
            bool cv2_in_seq = (i - sequencer_state->cv2_offset + 8) % 8 < sequencer_state->length_cv2;
            green_brightness = cv1_in_seq ? fade : 0;
            red_brightness   = cv2_in_seq ? fade : 0;
            if (inputs->gate_buttons[i]) {
                gate1_in_seq |= cv1_in_seq;
                gate2_in_seq |= cv2_in_seq;
            }
        } else {
            green_brightness = (i == sequencer_state->cv1_step) ? leds_maxBrightness : 0;
            red_brightness   = (i == (sequencer_state->cv2_step + sequencer_state->cv2_offset + 8) % 8) ? leds_maxBrightness : 0;
        }

        uint8_t orange_brightness = inputs->gate_buttons[i] ? leds_maxBrightness : 0;

        IS31_SetPWM(led_driver, green_channels[i],  Leds_ScaleBrightness(green_brightness,  LEDS_GREEN_BRIGHTNESS_PCT));
        IS31_SetPWM(led_driver, red_channels[i],    Leds_ScaleBrightness(red_brightness,    LEDS_RED_BRIGHTNESS_PCT));
        IS31_SetPWM(led_driver, orange_channels[i], Leds_ScaleBrightness(orange_brightness, LEDS_ORANGE_BRIGHTNESS_PCT));
    }

    uint8_t gate1_brightness, gate2_brightness, mid_brightness;
    if (fade) {
        gate1_brightness = gate1_in_seq ? fade : 0;
        gate2_brightness = gate2_in_seq ? fade : 0;
        mid_brightness   = fade;
    } else {
        gate1_brightness = sequencer_state->gate1_active   ? leds_maxBrightness : 0;
        gate2_brightness = sequencer_state->gate2_active   ? leds_maxBrightness : 0;
        mid_brightness   = sequencer_state->mid_led_active ? leds_maxBrightness : 0;
    }
    IS31_SetPWM(led_driver, LEDS_GATE1, Leds_ScaleBrightness(gate1_brightness, LEDS_GREEN_BRIGHTNESS_PCT));
    IS31_SetPWM(led_driver, LEDS_GATE2,   Leds_ScaleBrightness(gate2_brightness, LEDS_RED_BRIGHTNESS_PCT));
    IS31_SetPWM(led_driver, LEDS_MID,    Leds_ScaleBrightness(mid_brightness,   LEDS_MID_BRIGHTNESS_PCT));

    // Frame not sent: retry next pass
    if (led_driver->i2c_busy || IS31_Update(led_driver) != HAL_OK)
        leds_refresh = true;
}