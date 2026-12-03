/*
 * Input stage of the front inputs 9..12 (include/ff802/input_ctl.h):
 * addresses, the only allowed writes (Inst of 9..12 with 0/1), refusal of
 * 48 V and of everything else, entries and labels, SysEx bytes.
 */
#include "ff802/input_ctl.h"
#include "ff802/mixer_init.h"
#include "test_common.h"

static void test_addresses(void)
{
    /* (input-1) << 8 | param: Mic/Inst 9..12 are hardware inputs 8..11 */
    CHECK_EQ_U32(ff802_input_param_addr(9, FF802_INPUT_PARAM_INST), 0x0809);
    CHECK_EQ_U32(ff802_input_param_addr(10, FF802_INPUT_PARAM_INST), 0x0909);
    CHECK_EQ_U32(ff802_input_param_addr(11, FF802_INPUT_PARAM_INST), 0x0A09);
    CHECK_EQ_U32(ff802_input_param_addr(12, FF802_INPUT_PARAM_INST), 0x0B09);
    CHECK_EQ_U32(ff802_input_param_addr(9, FF802_INPUT_PARAM_48V), 0x0808);
    CHECK_EQ_U32(ff802_input_param_addr(12, FF802_INPUT_PARAM_48V), 0x0B08);
    for (unsigned i = 0; i < 40; i++)
        if (i < 9 || i > 12)
            CHECK(ff802_input_param_addr(i, FF802_INPUT_PARAM_INST) == 0);
    CHECK(ff802_input_param_addr(10, 0x100) == 0);
}

static void test_allowed_writes(void)
{
    /* over all 65536 addresses and the values 0, 1, 2, 0xFFFF: exactly
     * the four Inst registers with 0 or 1 */
    unsigned allowed = 0;
    for (unsigned a = 0; a <= 0xFFFFu; a++) {
        const uint16_t vals[] = { 0, 1, 2, 0xFFFF };
        for (unsigned v = 0; v < 4; v++) {
            int ok = ff802_input_write_allowed((uint16_t)a, vals[v]);
            int want = (a == 0x0809 || a == 0x0909 || a == 0x0A09 || a == 0x0B09) && vals[v] <= 1;
            CHECK(ok == want);
            allowed += (unsigned)ok;
        }
    }
    CHECK_EQ_U32(allowed, 8);
    /* 48 V of 9..12 never, whatever the value */
    for (unsigned i = 9; i <= 12; i++) {
        CHECK(!ff802_input_write_allowed(ff802_input_param_addr(i, FF802_INPUT_PARAM_48V), 0));
        CHECK(!ff802_input_write_allowed(ff802_input_param_addr(i, FF802_INPUT_PARAM_48V), 1));
    }
    /* gain of the line inputs 1..8 (0x07) and mixer registers: never */
    CHECK(!ff802_input_write_allowed(0x0007, 0));
    CHECK(!ff802_input_write_allowed(0x0707, 120));
    CHECK(!ff802_input_write_allowed(0x4209, 0x2666));
    CHECK(!ff802_input_write_allowed(0x2600, 0));
    CHECK(!ff802_input_write_allowed(0x3D44, 0xFFFE));
}

static void test_entries(void)
{
    ff802_mixer_entry e;
    char label[64];
    CHECK(ff802_input_inst_entry(10, 1, &e) == 0);
    CHECK(e.addr == 0x0909 && e.value == 1 && e.kind == FF802_MIXER_INPUT_INST &&
          e.source == 10 && e.channel == 0);
    ff802_mixer_entry_label(&e, label, sizeof label);
    CHECK(strcmp(label, "Input 10 Inst (TS jack), on") == 0);
    CHECK(ff802_input_inst_entry(12, 0, &e) == 0);
    CHECK(e.addr == 0x0B09 && e.value == 0);
    ff802_mixer_entry_label(&e, label, sizeof label);
    CHECK(strcmp(label, "Input 12 Inst (TS jack), off") == 0);
    CHECK(ff802_input_inst_entry(9, 7, &e) == 0 && e.value == 1);   /* any nonzero: on */
    CHECK(ff802_input_inst_entry(8, 1, &e) == -1);
    CHECK(ff802_input_inst_entry(13, 1, &e) == -1);
    CHECK(ff802_input_inst_entry(10, 1, NULL) == -1);
    for (unsigned i = 9; i <= 12; i++)
        for (int on = 0; on <= 1; on++) {
            CHECK(ff802_input_inst_entry(i, on, &e) == 0);
            CHECK(ff802_input_write_allowed(e.addr, e.value));
        }
}

static void test_sysex(void)
{
    /* bytes computed with the independent shell encoder (test_input_tool.sh) */
    uint8_t m[FF802_MIXER_SYSEX_SIZE];
    const uint8_t on10[] = { 0xF0, 0x00, 0x20, 0x0D, 0x10, 0x00, 0x01, 0x00, 0x24, 0x48, 0x00, 0xF7 };
    const uint8_t off10[] = { 0xF0, 0x00, 0x20, 0x0D, 0x10, 0x00, 0x00, 0x00, 0x24, 0x48, 0x08, 0xF7 };
    CHECK(ff802_rme_sysex_reg(0x0909, 1, m) == FF802_OK && memcmp(m, on10, sizeof m) == 0);
    CHECK(ff802_rme_sysex_reg(0x0909, 0, m) == FF802_OK && memcmp(m, off10, sizeof m) == 0);
}

static void test_not_in_table(void)
{
    /* the mixer initialisation never contains an input stage register */
    const ff802_mixer_entry *t = ff802_mixer_init_table();
    for (unsigned i = 0; i < FF802_MIXER_INIT_COUNT; i++) {
        CHECK(t[i].kind != FF802_MIXER_INPUT_INST);
        CHECK(t[i].addr >= 0x1E00);
        CHECK(!ff802_input_write_allowed(t[i].addr, t[i].value));
    }
}

int main(void)
{
    test_addresses();
    test_allowed_writes();
    test_entries();
    test_sysex();
    test_not_in_table();
    TEST_EXIT();
}
