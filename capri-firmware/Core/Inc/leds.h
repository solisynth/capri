// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef __LEDS_H
#define __LEDS_H


#include <stdint.h>
#include "is31fl3235a.h"
#include "sequencer.h"
#include "uart.h"


// IS31FL3235A channel (0-based) per LED, OUTn = datasheet pin name
#define LEDS_MID          12  // BLUE   (OUT13)

#define LEDS_CH1_RED      24  // RED1   (OUT25)
#define LEDS_CH1_GREEN    23  // GREEN1 (OUT24)
#define LEDS_CH1_ORANGE   16  // ORANGE1(OUT17)

#define LEDS_CH2_RED      21  // RED2   (OUT22)
#define LEDS_CH2_GREEN    22  // GREEN2 (OUT23)
#define LEDS_CH2_ORANGE   14  // ORANGE2(OUT15)

#define LEDS_CH3_RED      0   // RED3   (OUT1)
#define LEDS_CH3_GREEN    1   // GREEN3 (OUT2)
#define LEDS_CH3_ORANGE   10  // ORANGE3(OUT11)

#define LEDS_CH4_RED      2   // RED4   (OUT3)
#define LEDS_CH4_GREEN    3   // GREEN4 (OUT4)
#define LEDS_CH4_ORANGE   8   // ORANGE4(OUT9)

#define LEDS_CH5_RED      4   // RED5   (OUT5)
#define LEDS_CH5_GREEN    5   // GREEN5 (OUT6)
#define LEDS_CH5_ORANGE   9   // ORANGE5(OUT10)

#define LEDS_CH6_RED      6   // RED6   (OUT7)
#define LEDS_CH6_GREEN    7   // GREEN6 (OUT8)
#define LEDS_CH6_ORANGE   11  // ORANGE6(OUT12)

#define LEDS_CH7_RED      15  // RED7   (OUT16)
#define LEDS_CH7_GREEN    18  // GREEN7 (OUT19)
#define LEDS_CH7_ORANGE   13  // ORANGE7(OUT14)

#define LEDS_CH8_RED      20  // RED8   (OUT21)
#define LEDS_CH8_GREEN    19  // GREEN8 (OUT20)
#define LEDS_CH8_ORANGE   17  // ORANGE8(OUT18)

#define LEDS_GATE1        26  // GREEN9 (OUT27)
#define LEDS_GATE2        25  // RED9   (OUT26)

// leds_maxBrightness range (set at boot by holding RESET). Rext = 15k caps every
// channel at ~5 mA, so even all channels at 255 are thermally safe.
#define LEDS_BRIGHTNESS_MIN      6u
#define LEDS_BRIGHTNESS_MAX      255u
#define LEDS_BRIGHTNESS_DEFAULT  57u

// Colour balance: PWM scaled per colour so all look equally bright (tuned by eye)
#define LEDS_RED_BRIGHTNESS_PCT     100u
#define LEDS_GREEN_BRIGHTNESS_PCT   60u
#define LEDS_ORANGE_BRIGHTNESS_PCT  15u
#define LEDS_MID_BRIGHTNESS_PCT     0u   // 0 % → PWM 1 when lit (dimmest possible)

// Fast clocks alias against the 20 ms LED refresh. Above ENTER_HZ the display
// switches to a "fade" view: every step in the sequence lights, brightening per
// octave up to leds_maxBrightness at FULL_HZ. EXIT < ENTER adds hysteresis.
#define LEDS_FADE_ENTER_HZ   50UL
#define LEDS_FADE_EXIT_HZ    45UL
#define LEDS_FADE_FULL_HZ    2000UL

extern uint8_t leds_maxBrightness;
extern volatile bool leds_refresh;      // set to request a redraw
extern uint8_t leds_fadeStartOffset;    // fade view starts this far below leds_maxBrightness

void Leds_Update(IS31_Handle_t *led_driver, Sequencer_State_t *sequencer_state, Sequencer_Inputs_t *inputs);
void Leds_ShowBrightnessSetup(IS31_Handle_t *led_driver, uint8_t brightness);

#endif /* __LEDS_H */
