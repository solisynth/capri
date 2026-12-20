// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#include "board.h"
#include "main.h"

Mux_Pins_t board_muxCv1 = {
    .a_port = A1_GPIO_Port,
    .a_pin  = A1_Pin,
    .b_port = B1_GPIO_Port,
    .b_pin  = B1_Pin,
    .c_port = C1_GPIO_Port,
    .c_pin  = C1_Pin,
    .en_port = nENABLE_MUX_GPIO_Port,
    .en_pin  = nENABLE_MUX_Pin
};

Mux_Pins_t board_muxCv2 = {
    .a_port = A2_GPIO_Port,
    .a_pin  = A2_Pin,
    .b_port = B2_GPIO_Port,
    .b_pin  = B2_Pin,
    .c_port = C2_GPIO_Port,
    .c_pin  = C2_Pin,
    .en_port = nENABLE_MUX_GPIO_Port,
    .en_pin  = nENABLE_MUX_Pin
};
