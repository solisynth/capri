// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef __NVM_H
#define __NVM_H

#include <stdint.h>
#include <stdbool.h>
#include "sequencer.h"

/*
 * Wear-levelled settings log in the last 8 flash pages (56-63, 0x0801C000).
 * Must match the NVM region in capri_FLASH.ld.
 */
#define NVM_FLASH_ORIGIN        0x08000000UL
#define NVM_FLASH_SIZE          0x20000UL   /* 128 KB */
#define NVM_PAGE_SIZE           0x800U
#define NVM_NUM_PAGES           8U
#define NVM_FIRST_PAGE          ((NVM_FLASH_SIZE / NVM_PAGE_SIZE) - NVM_NUM_PAGES)
#define NVM_BASE_ADDR           (NVM_FLASH_ORIGIN + NVM_FIRST_PAGE * NVM_PAGE_SIZE)
#define NVM_RECORDS_PER_PAGE    (NVM_PAGE_SIZE / sizeof(Nvm_Record_t))

/* Save once the settings have been left alone this long */
#define NVM_SAVE_DEBOUNCE_MS    5000U

#define NVM_RECORD_ADDR(page, slot) \
    (NVM_BASE_ADDR + (uint32_t)(page) * NVM_PAGE_SIZE + (uint32_t)(slot) * sizeof(Nvm_Record_t))

/*
 * One record = 24 bytes (3 doublewords, flash is programmed 64 bits at a time).
 * seq_num 0xFFFFFFFF = blank slot; the valid record with the highest seq_num wins.
 * checksum = 16-bit byte sum of everything before it.
 */
typedef struct __attribute__((packed, aligned(8))) {
    uint32_t seq_num;           /* offset  0 */
    uint8_t  length_cv1;        /* offset  4 */
    uint8_t  length_cv2;        /* offset  5 */
    uint8_t  brightness;        /* offset  6 */
    uint8_t  _pad0[1];          /* offset  7 */
    uint8_t  gate_buttons[8];   /* offset  8, 0 or 1 */
    uint16_t checksum;          /* offset 16 */
    uint8_t  _pad1[6];          /* offset 18 */
} Nvm_Record_t;

void Nvm_Load(Sequencer_State_t *state, Sequencer_Inputs_t *inputs);
void Nvm_Save(const Sequencer_State_t *state, const Sequencer_Inputs_t *inputs);
void Nvm_UpdateSave(uint32_t tick, const Sequencer_State_t *state, const Sequencer_Inputs_t *inputs);

#endif /* __NVM_H */
