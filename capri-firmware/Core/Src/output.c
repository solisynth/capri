// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#include "output.h"

void Output_Init(Output_Handle_t *handle, const Mux_Pins_t *mux_cv1, const Mux_Pins_t *mux_cv2)
{
    handle->mux_cv1 = mux_cv1;
    handle->mux_cv2 = mux_cv2;

    Mux_Enable(handle->mux_cv1);
    Mux_Enable(handle->mux_cv2);
}

void Output_Update(const Output_Handle_t *handle, const Sequencer_State_t *state)
{
    Mux_SetChannel(handle->mux_cv1, state->cv1_step % 8);
    Mux_SetChannel(handle->mux_cv2, (state->cv2_step + state->cv2_offset + 8) % 8);
}