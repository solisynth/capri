// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef   __INPUTS_H
#define   __INPUTS_H

#define INPUTS_GATE_BUTTON_DEBOUNCE_MS 30  // shorter presses are ignored

// PW pot and CV, summed in firmware
#define INPUTS_PW_POT_ADC_CHANNEL   ADC_CHANNEL_7   // PA7 PW_SETTING_POT
#define INPUTS_PW_CV_ADC_CHANNEL    ADC_CHANNEL_1   // PA1 PW_SETTING_CV

#include "stm32g0xx_hal.h"
#include "adc.h"
#include <stdint.h>
#include "sequencer.h"
#include "output.h"
#include "uart.h"
#include "utils.h"

void Inputs_Init(ADC_HandleTypeDef *hadc, Sequencer_Inputs_t *inputs, Sequencer_State_t *state,
                const Output_Handle_t *output_handle, TIM_HandleTypeDef *htim_gate);
void Inputs_Update(void);
void Inputs_UpdateDebounced(void);

uint16_t Inputs_ReadPwPot(void);
uint16_t Inputs_ReadPwCv(void);
int8_t Inputs_ReadCv2Offset(void);
Sequencer_Mode_t Inputs_ReadMode(void);
void Inputs_UpdateGateButtons(void);
bool Inputs_ReadRun(void);

#endif /* __INPUTS_H */
