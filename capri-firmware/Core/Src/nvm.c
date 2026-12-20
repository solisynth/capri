// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#include "nvm.h"
#include "leds.h"
#include "stm32g0xx_hal.h"
#include <string.h>
#include <stddef.h>

_Static_assert(sizeof(Nvm_Record_t) == 24, "Nvm_Record_t must be 24 bytes");
_Static_assert(NVM_FLASH_ORIGIN == FLASH_BASE, "NVM flash origin mismatch");
_Static_assert(NVM_PAGE_SIZE == FLASH_PAGE_SIZE, "NVM page size mismatch");
_Static_assert(NVM_FIRST_PAGE == 56U, "NVM must occupy pages 56-63");
_Static_assert(NVM_BASE_ADDR == 0x0801C000UL, "NVM base must be 0x0801C000");
_Static_assert(NVM_BASE_ADDR + NVM_NUM_PAGES * NVM_PAGE_SIZE == NVM_FLASH_ORIGIN + NVM_FLASH_SIZE,
               "NVM region must end at the top of 128 KB flash");
_Static_assert(NVM_RECORDS_PER_PAGE <= 255U, "slot index is uint8_t");

/* The settings Nvm_UpdateSave watches. Brightness is saved only by the boot setup. */
typedef struct {
    uint8_t length_cv1;
    uint8_t length_cv2;
    uint8_t gate_buttons[8];    /* 0 or 1 */
} Nvm_Settings_t;

static Nvm_Settings_t nvm_seen;             /* settings at the last main-loop pass */
static uint32_t       nvm_change_tick = 0;  /* last change, or last save attempt */

/* Last written slot. Starts at the very end so the first save wraps to
 * page 0, slot 0 and erases that page first. */
static uint8_t     nvm_page      = NVM_NUM_PAGES - 1;
static uint8_t     nvm_slot      = NVM_RECORDS_PER_PAGE - 1;
static uint32_t    nvm_seq_num   = 0;

static Nvm_Record_t nvm_last_saved;  /* copy of the current record in flash */

/* Unit tests read the NVM region from a RAM copy of the flash */
#ifdef NVM_TEST_FLASH
#define NVM_RECORD_PTR(page, slot) \
    ((const Nvm_Record_t *)&NVM_TEST_FLASH[NVM_RECORD_ADDR(page, slot) - FLASH_BASE])
#else
#define NVM_RECORD_PTR(page, slot) ((const Nvm_Record_t *)NVM_RECORD_ADDR(page, slot))
#endif

static Nvm_Settings_t Nvm_GetSettings(const Sequencer_State_t *state, const Sequencer_Inputs_t *inputs)
{
    Nvm_Settings_t s;
    s.length_cv1 = state->length_cv1;
    s.length_cv2 = state->length_cv2;
    for (int i = 0; i < 8; i++) {
        s.gate_buttons[i] = inputs->gate_buttons[i] ? 1U : 0U;
    }
    return s;
}

static bool Nvm_DiffersFromFlash(const Nvm_Settings_t *s)
{
    return s->length_cv1 != nvm_last_saved.length_cv1 ||
           s->length_cv2 != nvm_last_saved.length_cv2 ||
           memcmp(s->gate_buttons, nvm_last_saved.gate_buttons, sizeof(s->gate_buttons)) != 0;
}

static uint16_t Nvm_CalcChecksum(const Nvm_Record_t *r)
{
    uint16_t sum = 0;
    const uint8_t *p = (const uint8_t *)r;
    for (size_t i = 0; i < offsetof(Nvm_Record_t, checksum); i++) {
        sum += p[i];
    }
    return sum;
}

/* Restore the newest valid record, or defaults if there is none */
void Nvm_Load(Sequencer_State_t *state, Sequencer_Inputs_t *inputs)
{
    const Nvm_Record_t *best      = NULL;
    uint8_t            best_page = 0;
    uint8_t            best_slot = 0;
    uint32_t           best_seq  = 0;

    for (uint8_t p = 0; p < NVM_NUM_PAGES; p++) {
        for (uint8_t s = 0; s < NVM_RECORDS_PER_PAGE; s++) {
            const Nvm_Record_t *r = NVM_RECORD_PTR(p, s);
            if (r->seq_num == 0xFFFFFFFFU) continue;
            if (Nvm_CalcChecksum(r) != r->checksum) continue;
            if (best == NULL || r->seq_num > best_seq) {
                best      = r;
                best_page = p;
                best_slot = s;
                best_seq  = r->seq_num;
            }
        }
    }

    if (best != NULL) {
        state->length_cv1 = best->length_cv1;
        state->length_cv2 = best->length_cv2;
        leds_maxBrightness = (best->brightness >= LEDS_BRIGHTNESS_MIN && best->brightness <= LEDS_BRIGHTNESS_MAX)
                             ? best->brightness : LEDS_BRIGHTNESS_DEFAULT;
        for (int i = 0; i < 8; i++) {
            inputs->gate_buttons[i] = (best->gate_buttons[i] != 0);
        }
        nvm_page    = best_page;
        nvm_slot    = best_slot;
        nvm_seq_num = best_seq;
        memcpy(&nvm_last_saved, best, sizeof(Nvm_Record_t));
    } else {
        /* First boot or all records corrupt */
        state->length_cv1 = 8;
        state->length_cv2 = 8;
        leds_maxBrightness = LEDS_BRIGHTNESS_DEFAULT;
        for (int i = 0; i < 8; i++) {
            inputs->gate_buttons[i] = true;
        }
        nvm_page    = NVM_NUM_PAGES - 1;
        nvm_slot    = NVM_RECORDS_PER_PAGE - 1;
        nvm_seq_num = 0;
        memset(&nvm_last_saved, 0xFF, sizeof(Nvm_Record_t));
    }

    nvm_seen        = Nvm_GetSettings(state, inputs);
    nvm_change_tick = HAL_GetTick();
}

/* Write a new record to the next slot, erasing the page when entering it */
void Nvm_Save(const Sequencer_State_t *state, const Sequencer_Inputs_t *inputs)
{
    nvm_slot++;
    if (nvm_slot >= NVM_RECORDS_PER_PAGE) {
        nvm_slot = 0;
        nvm_page = (nvm_page + 1) % NVM_NUM_PAGES;

        FLASH_EraseInitTypeDef erase = {
            .TypeErase = FLASH_TYPEERASE_PAGES,
            .Banks     = FLASH_BANK_1,
            .Page      = NVM_FIRST_PAGE + nvm_page,
            .NbPages   = 1,
        };
        uint32_t page_error = 0;
        HAL_FLASH_Unlock();
        HAL_StatusTypeDef status = HAL_FLASHEx_Erase(&erase, &page_error);
        HAL_FLASH_Lock();
        if (status != HAL_OK) {
            return;
        }
    }

    nvm_seq_num++;

    Nvm_Record_t buf;
    memset(&buf, 0, sizeof(buf));
    buf.seq_num    = nvm_seq_num;
    buf.length_cv1 = state->length_cv1;
    buf.length_cv2 = state->length_cv2;
    buf.brightness = leds_maxBrightness;
    for (int i = 0; i < 8; i++) {
        buf.gate_buttons[i] = inputs->gate_buttons[i] ? 1U : 0U;
    }
    buf.checksum = Nvm_CalcChecksum(&buf);

    uint32_t        addr   = NVM_RECORD_ADDR(nvm_page, nvm_slot);
    const uint64_t *dwords = (const uint64_t *)&buf;

    HAL_FLASH_Unlock();
    for (int i = 0; i < 3; i++) {
        HAL_StatusTypeDef status = HAL_FLASH_Program(
            FLASH_TYPEPROGRAM_DOUBLEWORD,
            addr + (uint32_t)(i * 8),
            dwords[i]);
        if (status != HAL_OK) {
            HAL_FLASH_Lock();
            return;
        }
    }
    HAL_FLASH_Lock();

    memcpy(&nvm_last_saved, &buf, sizeof(Nvm_Record_t));
}

/* Call every main-loop pass. Saves once the settings have been left alone for
 * NVM_SAVE_DEBOUNCE_MS: every change restarts the wait, so a burst of changes
 * costs a single flash write, made while nobody is touching the module. */
void Nvm_UpdateSave(uint32_t tick, const Sequencer_State_t *state, const Sequencer_Inputs_t *inputs)
{
    Nvm_Settings_t now = Nvm_GetSettings(state, inputs);

    if (memcmp(&now, &nvm_seen, sizeof(now)) != 0) {
        nvm_seen        = now;
        nvm_change_tick = tick;
        return;
    }

    if ((tick - nvm_change_tick) < NVM_SAVE_DEBOUNCE_MS) return;
    if (!Nvm_DiffersFromFlash(&now)) return;

    nvm_change_tick = tick;     /* a failed save is retried after another wait */
    Nvm_Save(state, inputs);
}
