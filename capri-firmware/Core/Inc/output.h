// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef __OUTPUT_H
#define __OUTPUT_H

#include "mux.h"
#include "sequencer.h"

// CV1 mux plays cv1_step, CV2 mux plays cv2_step + cv2_offset
typedef struct Output_Handle_t
{
    const Mux_Pins_t *mux_cv1;
    const Mux_Pins_t *mux_cv2;
} Output_Handle_t;

// Store both muxes and enable them
void Output_Init(Output_Handle_t *handle, const Mux_Pins_t *mux_cv1, const Mux_Pins_t *mux_cv2);

// Switch both muxes to the current steps
void Output_Update(const Output_Handle_t *handle, const Sequencer_State_t *state);

#endif /* __OUTPUT_H */
