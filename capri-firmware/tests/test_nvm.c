// SPDX-FileCopyrightText: 2026 Solisynth
// SPDX-License-Identifier: GPL-3.0-or-later

#include "unity.h"
#include "fake_hal.h"
#define NVM_TEST_FLASH fake_flash
#include "nvm.c"

/* ---- Stubs ---------------------------------------------------------------- */
uint8_t leds_maxBrightness;

/* ---- Helpers ------------------------------------------------------------- */
static Sequencer_State_t  st;
static Sequencer_Inputs_t in;

#define RECORDS_TOTAL (NVM_NUM_PAGES * NVM_RECORDS_PER_PAGE)

static uint8_t *RecordBytes(uint32_t page, uint32_t slot)
{
    return &fake_flash[NVM_RECORD_ADDR(page, slot) - FLASH_BASE];
}

// Power cycle: RAM state back to its initial values, flash kept, then load
static void Reboot(void)
{
    nvm_page           = NVM_NUM_PAGES - 1;
    nvm_slot           = NVM_RECORDS_PER_PAGE - 1;
    nvm_seq_num        = 0;
    memset(&nvm_last_saved, 0, sizeof(nvm_last_saved));
    memset(&st, 0, sizeof(st));
    memset(&in, 0, sizeof(in));
    leds_maxBrightness = 0;
    Nvm_Load(&st, &in);
}

static void SetSettings(uint8_t len1, uint8_t len2, uint8_t brightness, uint8_t gates)
{
    st.length_cv1 = len1;
    st.length_cv2 = len2;
    leds_maxBrightness = brightness;
    for (int i = 0; i < 8; i++) in.gate_buttons[i] = (gates >> i) & 1U;
}

static void AssertSettings(uint8_t len1, uint8_t len2, uint8_t brightness, uint8_t gates)
{
    TEST_ASSERT_EQUAL_UINT8(len1, st.length_cv1);
    TEST_ASSERT_EQUAL_UINT8(len2, st.length_cv2);
    TEST_ASSERT_EQUAL_UINT8(brightness, leds_maxBrightness);
    for (int i = 0; i < 8; i++) TEST_ASSERT_EQUAL((gates >> i) & 1U, in.gate_buttons[i]);
}

void setUp(void)
{
    Fake_Reset();
    Reboot();
}

void tearDown(void) {}

/* ---- Layout ---------------------------------------------------------------- */
static void test_region_is_the_last_8_pages(void)
{
    TEST_ASSERT_EQUAL_HEX32(0x0801C000UL, NVM_RECORD_ADDR(0, 0));
    TEST_ASSERT_LESS_OR_EQUAL_HEX32(0x08020000UL,
        NVM_RECORD_ADDR(NVM_NUM_PAGES - 1, NVM_RECORDS_PER_PAGE - 1) + sizeof(Nvm_Record_t));
    TEST_ASSERT_EQUAL_UINT32(85, NVM_RECORDS_PER_PAGE);
}

/* ---- Load ------------------------------------------------------------------ */
static void test_blank_flash_loads_defaults(void)
{
    AssertSettings(8, 8, LEDS_BRIGHTNESS_DEFAULT, 0xFF);
    TEST_ASSERT_EQUAL_UINT32(0, fake_flash_program_count);
}

static void test_settings_survive_a_power_cycle(void)
{
    SetSettings(3, 5, 100, 0xA5);
    Nvm_Save(&st, &in);
    Reboot();
    AssertSettings(3, 5, 100, 0xA5);
}

static void test_first_save_erases_page_0_and_writes_slot_0(void)
{
    SetSettings(4, 4, 60, 0x0F);
    Nvm_Save(&st, &in);
    TEST_ASSERT_EQUAL_UINT32(1, fake_flash_erase_count);
    TEST_ASSERT_EQUAL_UINT32(3, fake_flash_program_count);      // 3 doublewords
    Nvm_Record_t r;
    memcpy(&r, RecordBytes(0, 0), sizeof(r));
    TEST_ASSERT_EQUAL_UINT32(1, r.seq_num);
    TEST_ASSERT_EQUAL_UINT16(Nvm_CalcChecksum(&r), r.checksum);
}

static void test_newest_record_wins_after_wrapping_all_pages(void)
{
    const int saves = RECORDS_TOTAL * 2 + 17;
    for (int i = 0; i < saves; i++) {
        SetSettings((uint8_t)(i % 8 + 1), (uint8_t)((i + 3) % 8 + 1), 60, (uint8_t)i);
        Nvm_Save(&st, &in);
    }
    // Every page entered gets erased once, programming never hits unerased flash
    TEST_ASSERT_EQUAL_UINT32((saves + NVM_RECORDS_PER_PAGE - 1) / NVM_RECORDS_PER_PAGE,
                             fake_flash_erase_count);
    TEST_ASSERT_EQUAL_UINT32((uint32_t)saves * 3, fake_flash_program_count);
    Reboot();
    int last = saves - 1;
    AssertSettings((uint8_t)(last % 8 + 1), (uint8_t)((last + 3) % 8 + 1), 60, (uint8_t)last);
}

static void test_saving_after_reboot_continues_the_log(void)
{
    for (int i = 0; i < 10; i++) {
        SetSettings(2, 2, 60, (uint8_t)i);
        Nvm_Save(&st, &in);
    }
    Reboot();
    uint32_t programs = fake_flash_program_count;
    SetSettings(7, 6, 80, 0x3C);
    Nvm_Save(&st, &in);
    TEST_ASSERT_EQUAL_UINT32(programs + 3, fake_flash_program_count);   // no failed write
    TEST_ASSERT_EQUAL_UINT32(1, fake_flash_erase_count);                // still page 0
    Reboot();
    AssertSettings(7, 6, 80, 0x3C);
}

static void test_reboot_at_page_end_moves_to_next_page(void)
{
    for (uint32_t i = 0; i < NVM_RECORDS_PER_PAGE; i++) {
        SetSettings(2, 2, 60, 0x01);
        Nvm_Save(&st, &in);
    }
    Reboot();
    SetSettings(5, 5, 60, 0x02);
    Nvm_Save(&st, &in);
    TEST_ASSERT_EQUAL_UINT32(2, fake_flash_erase_count);
    Reboot();
    AssertSettings(5, 5, 60, 0x02);
}

static void test_corrupt_newest_record_falls_back_to_previous(void)
{
    SetSettings(3, 3, 60, 0x11);
    Nvm_Save(&st, &in);
    SetSettings(6, 6, 60, 0x22);
    Nvm_Save(&st, &in);
    RecordBytes(0, 1)[4] ^= 0x01;           // flip a bit in length_cv1
    Reboot();
    AssertSettings(3, 3, 60, 0x11);
}

// Power lost after the first doubleword: seq_num written, the rest still erased
static void test_torn_write_falls_back_to_previous(void)
{
    SetSettings(3, 3, 60, 0x11);
    Nvm_Save(&st, &in);
    SetSettings(6, 6, 60, 0x22);
    Nvm_Save(&st, &in);
    memset(RecordBytes(0, 1) + 8, 0xFF, 16);
    Reboot();
    AssertSettings(3, 3, 60, 0x11);
}

static void test_out_of_range_brightness_loads_default(void)
{
    SetSettings(4, 4, LEDS_BRIGHTNESS_MIN - 1, 0xFF);
    Nvm_Save(&st, &in);
    Reboot();
    TEST_ASSERT_EQUAL_UINT8(LEDS_BRIGHTNESS_DEFAULT, leds_maxBrightness);
    TEST_ASSERT_EQUAL_UINT8(4, st.length_cv1);
}

static void test_failed_erase_writes_nothing(void)
{
    fake_flash_fail = true;
    SetSettings(4, 4, 60, 0xFF);
    Nvm_Save(&st, &in);
    TEST_ASSERT_EQUAL_UINT32(0, fake_flash_program_count);
    fake_flash_fail = false;
    Reboot();
    AssertSettings(8, 8, LEDS_BRIGHTNESS_DEFAULT, 0xFF);
}

/* ---- Save timing ------------------------------------------------------------- */
// Main loop from `from` to `to` ms in 1 ms passes; returns the saves made
static uint32_t Loop(uint32_t from, uint32_t to)
{
    uint32_t programs = fake_flash_program_count;
    for (uint32_t t = from; t != to; t++) {
        fake_tick = t;
        Nvm_UpdateSave(t, &st, &in);
    }
    return (fake_flash_program_count - programs) / 3;
}

// Saved settings and a running main loop at 1000 ms
static void StartSaved(void)
{
    SetSettings(8, 8, 60, 0xFF);
    Nvm_Save(&st, &in);
    fake_tick = 1000;
    Reboot();
    Loop(1000, 2000);
}

static void test_no_change_never_saves(void)
{
    StartSaved();
    TEST_ASSERT_EQUAL_UINT32(0, Loop(2000, 200000));
}

static void test_change_is_saved_5_s_after_it(void)
{
    StartSaved();
    in.gate_buttons[3] = false;
    TEST_ASSERT_EQUAL_UINT32(0, Loop(2000, 2000 + NVM_SAVE_DEBOUNCE_MS));
    TEST_ASSERT_EQUAL_UINT32(1, Loop(2000 + NVM_SAVE_DEBOUNCE_MS, 2001 + NVM_SAVE_DEBOUNCE_MS));
    TEST_ASSERT_EQUAL_UINT32(0, Loop(2001 + NVM_SAVE_DEBOUNCE_MS, 100000));     // once
    Reboot();
    TEST_ASSERT_FALSE(in.gate_buttons[3]);
}

static void test_burst_of_changes_is_one_save_after_the_last(void)
{
    StartSaved();
    uint32_t t = 2000;
    for (int i = 0; i < 20; i++) {          // a change every 2 s for 40 s
        in.gate_buttons[i % 8] = !in.gate_buttons[i % 8];
        TEST_ASSERT_EQUAL_UINT32(0, Loop(t, t + 2000));
        t += 2000;
    }
    st.length_cv1 = 3;                       // last change
    TEST_ASSERT_EQUAL_UINT32(0, Loop(t, t + NVM_SAVE_DEBOUNCE_MS));
    TEST_ASSERT_EQUAL_UINT32(1, Loop(t + NVM_SAVE_DEBOUNCE_MS, t + 60000));
    Reboot();
    TEST_ASSERT_EQUAL_UINT8(3, st.length_cv1);
}

static void test_change_and_change_back_writes_nothing(void)
{
    StartSaved();
    st.length_cv2 = 2;
    Loop(2000, 3000);
    st.length_cv2 = 8;
    TEST_ASSERT_EQUAL_UINT32(0, Loop(3000, 60000));
}

static void test_first_boot_saves_defaults_once(void)
{
    // setUp booted on blank flash
    TEST_ASSERT_EQUAL_UINT32(1, Loop(0, 60000));
    Reboot();
    AssertSettings(8, 8, LEDS_BRIGHTNESS_DEFAULT, 0xFF);
}

static void test_failed_save_is_retried_after_another_wait(void)
{
    StartSaved();
    fake_flash_fail = true;
    st.length_cv1 = 5;
    Loop(2000, 2000 + NVM_SAVE_DEBOUNCE_MS + 1);    // first attempt fails
    fake_flash_fail = false;
    TEST_ASSERT_EQUAL_UINT32(0, Loop(2001 + NVM_SAVE_DEBOUNCE_MS, 2000 + 2 * NVM_SAVE_DEBOUNCE_MS));
    TEST_ASSERT_EQUAL_UINT32(1, Loop(2000 + 2 * NVM_SAVE_DEBOUNCE_MS, 60000));
}

static void test_save_timing_survives_tick_wraparound(void)
{
    StartSaved();
    const uint32_t t0 = 0xFFFFFFFFu - 1000;
    Loop(t0 - 10, t0);
    st.length_cv1 = 2;
    TEST_ASSERT_EQUAL_UINT32(0, Loop(t0, NVM_SAVE_DEBOUNCE_MS - 1001));    // across the wrap
    TEST_ASSERT_EQUAL_UINT32(1, Loop(NVM_SAVE_DEBOUNCE_MS - 1001, 20000));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_region_is_the_last_8_pages);
    RUN_TEST(test_blank_flash_loads_defaults);
    RUN_TEST(test_settings_survive_a_power_cycle);
    RUN_TEST(test_first_save_erases_page_0_and_writes_slot_0);
    RUN_TEST(test_newest_record_wins_after_wrapping_all_pages);
    RUN_TEST(test_saving_after_reboot_continues_the_log);
    RUN_TEST(test_reboot_at_page_end_moves_to_next_page);
    RUN_TEST(test_corrupt_newest_record_falls_back_to_previous);
    RUN_TEST(test_torn_write_falls_back_to_previous);
    RUN_TEST(test_out_of_range_brightness_loads_default);
    RUN_TEST(test_failed_erase_writes_nothing);
    RUN_TEST(test_no_change_never_saves);
    RUN_TEST(test_change_is_saved_5_s_after_it);
    RUN_TEST(test_burst_of_changes_is_one_save_after_the_last);
    RUN_TEST(test_change_and_change_back_writes_nothing);
    RUN_TEST(test_first_boot_saves_defaults_once);
    RUN_TEST(test_failed_save_is_retried_after_another_wait);
    RUN_TEST(test_save_timing_survives_tick_wraparound);
    return UNITY_END();
}
