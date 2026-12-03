/*
 * Input stage of the front inputs 9..12 (Mic/Inst 9..12) of the original
 * RME Fireface 802 in class-compliant mode: which settings exist, which
 * register writes are allowed. Pure protocol layer: no I/O.
 *
 * Inputs 9..12 (hardware input index i-1 = 8..11), per input:
 *
 *   Inst (TS jack)   register (i-1) << 8 | 0x09, value 0 = off, 1 = on
 *                    "Inst. Switches inputs 9 to 12 individually from XLR
 *                    to the TS jack." (RME Fireface 802 user's guide,
 *                    ch. 25.3.1 Settings, p. 57). Without Inst the input
 *                    uses the XLR socket only; a plug in the TS jack is
 *                    then not the source of the input.
 *                    Address and values: OSCMix fork (huddx01/oscmix,
 *                    device_ff802.c: INPUT_HIZ, reg 0x09, flag only for
 *                    "Mic/Inst 9".."12"; setbool sends 0/1) and
 *                    snd-firewire-ctl-services (latter.rs:
 *                    INPUT_MIC_INST_CMD = 0x09, mic channels 8..11,
 *                    value mic_insts[i] as i16). Not yet confirmed on the
 *                    unit (hardware test: the TS LED of the input).
 *   48 V             register (i-1) << 8 | 0x08 - NEVER written by this
 *                    project (ff802_input_write_allowed() refuses it).
 *                    latter.rs: the unit switches phantom power off while
 *                    Inst is on.
 *   Gain             no register in either source for 9..12; the gain is
 *                    set with the front knobs ("The front panel operation
 *                    ... is limited to the direct access on Gains and
 *                    Volume", user's guide p. 48). The digital gain 0x07
 *                    (0..+12 dB) exists only for the rear line inputs 1..8
 *                    and is not offered here.
 *
 * Nothing of the input stage can be read back: the unit sends no register
 * reports on its own (phase 2a), so a shown state is the last value this
 * program sent, not the state of the unit. The TS LED on the front shows
 * the real Inst state.
 */
#ifndef FF802_INPUT_CTL_H
#define FF802_INPUT_CTL_H

#include <stdint.h>

#include "ff802/mixer_init.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FF802_INPUT_FIRST      9u     /* Mic/Inst 9 */
#define FF802_INPUT_LAST      12u     /* Mic/Inst 12 */
#define FF802_INPUT_PARAM_48V  0x08u  /* phantom power: never written */
#define FF802_INPUT_PARAM_INST 0x09u  /* Inst: TS jack instead of XLR */

/* (input-1) << 8 | param for input 9..12, 0 otherwise. */
uint16_t ff802_input_param_addr(unsigned input, unsigned param);

/*
 * The register write that switches Inst of input 9..12 on (on != 0) or
 * off. Returns 0 and fills *e (kind FF802_MIXER_INPUT_INST, source = input,
 * channel 0), -1 for an input outside 9..12 or e == NULL.
 */
int ff802_input_inst_entry(unsigned input, int on, ff802_mixer_entry *e);

/*
 * 1 if (addr, value) is a write this project may send for the input
 * stage: exactly the Inst registers of inputs 9..12 with value 0 or 1.
 * Everything else, in particular 48 V (..08) and any gain register, is
 * refused (0).
 */
int ff802_input_write_allowed(uint16_t addr, uint16_t value);

#ifdef __cplusplus
}
#endif

#endif /* FF802_INPUT_CTL_H */
