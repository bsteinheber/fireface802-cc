#include "ff802/input_ctl.h"

#include <stddef.h>

uint16_t ff802_input_param_addr(unsigned input, unsigned param)
{
    if (input < FF802_INPUT_FIRST || input > FF802_INPUT_LAST || param > 0xFFu)
        return 0;
    return (uint16_t)(((input - 1u) << 8) | param);
}

int ff802_input_inst_entry(unsigned input, int on, ff802_mixer_entry *e)
{
    if (e == NULL || input < FF802_INPUT_FIRST || input > FF802_INPUT_LAST)
        return -1;
    e->addr = ff802_input_param_addr(input, FF802_INPUT_PARAM_INST);
    e->value = on ? 1u : 0u;
    e->channel = 0;
    e->kind = FF802_MIXER_INPUT_INST;
    e->source = (uint8_t)input;
    return 0;
}

int ff802_input_write_allowed(uint16_t addr, uint16_t value)
{
    for (unsigned i = FF802_INPUT_FIRST; i <= FF802_INPUT_LAST; i++)
        if (addr == ff802_input_param_addr(i, FF802_INPUT_PARAM_INST))
            return value <= 1u;
    return 0;
}
