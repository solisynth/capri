// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#include "adc.h"

uint16_t Adc_ReadChannel(ADC_HandleTypeDef *hadc, uint32_t channel)
{
    ADC_ChannelConfTypeDef config = {0};
    config.Channel = channel;
    config.Rank = ADC_REGULAR_RANK_1;
    // G0 only selects COMMON_1/_2 here; the sampling time itself is set in CubeMX
    config.SamplingTime = ADC_SAMPLINGTIME_COMMON_1;

    if (HAL_ADC_ConfigChannel(hadc, &config) != HAL_OK)
    {
        return 0;
    }

    if (HAL_ADC_Start(hadc) != HAL_OK)
    {
        return 0;
    }

    if (HAL_ADC_PollForConversion(hadc, HAL_MAX_DELAY) != HAL_OK)
    {
        return 0;
    }

    uint16_t adc_value = HAL_ADC_GetValue(hadc);
    return adc_value;
}