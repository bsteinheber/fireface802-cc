/*
 * ff802-input: input stage of the front inputs 9..12 of the original RME
 * Fireface 802 in class-compliant mode (see include/ff802/input_ctl.h).
 *
 *   ff802-input --list
 *   ff802-input --inst <9..12> on|off [--apply] [--connection <kernel name>]
 *   ff802-input --help | --version
 *
 * --list shows the inputs, what can be set and how (no device access).
 * --inst without --apply is a dry run: it shows the one register write,
 * finds the unit, its sound card and the MIDI port and sends nothing.
 * With --apply it asks for SEND on a terminal and sends exactly this one
 * message (ff802_mixer_run with a list of one entry; the same unit
 * selection, lock, port check and connection re-check as ff802-mixer-init).
 *
 * Settable: Inst (TS jack instead of XLR), on or off, one input at a time.
 * Never: 48 V phantom power (refused), any gain register (the gain of
 * inputs 9..12 is set with the front knobs), anything else. Nothing can
 * be read back from the unit: the front TS LED shows the real state.
 * Nothing is stored; the unit keeps the setting as it keeps its mixer
 * state (to be confirmed by the hardware test).
 *
 * Writes are compiled in only with FF802_ENABLE_MIXER_WRITE (the Debian
 * package build); otherwise --apply is refused ("disabled-build"). With
 * FF802_INPUT_SIM the same source is built as a test program with the
 * simulated MIDI backend below $FF802_AUTO_ROOT.
 *
 * Exit status: 0 done / dry run passed, 2 usage or refused option,
 * 3 nothing sent, 4 sending failed.
 */
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "ff802/auto_state.h"
#include "ff802/input_ctl.h"
#include "ff802/mixer_init.h"
#include "ff802/mixer_port.h"
#include "ff802/mixer_run.h"

#ifdef FF802_INPUT_SIM
#include "sim_midi.h"
#else
#include "ff802/midi_seq_alsa.h"
#endif

#ifndef FF802_VERSION
#define FF802_VERSION "unknown"
#endif

enum { EXIT_OK = 0, EXIT_USAGE = 2, EXIT_NOT_SENT = 3, EXIT_INCOMPLETE = 4 };

static void usage(FILE *out)
{
    fprintf(out,
        "Usage: ff802-input --list\n"
        "       ff802-input --inst <9..12> on|off [--apply] [--connection <kernel name>]\n"
        "       ff802-input --help | --version\n"
        "\n"
        "Input stage of the front inputs 9..12 (Mic/Inst) of an original RME\n"
        "Fireface 802 in class-compliant mode, through the ALSA sequencer port\n"
        "'Port 2' of the unit.\n"
        "\n"
        "  --list        what can be set for inputs 9..12; no device access\n"
        "  --inst N on   input N uses the TS jack (instrument, high impedance)\n"
        "  --inst N off  input N uses the XLR socket\n"
        "                without --apply: dry run (unit and port found, nothing sent)\n"
        "  --apply       ask for SEND, then send exactly this one register write\n"
        "\n"
        "Not settable here: 48 V phantom power (never written by this program)\n"
        "and the gain of inputs 9..12 (front knobs). Nothing is read back from\n"
        "the unit: the TS LED of the input shows the real state.\n"
        "\n"
        "Exit status: 0 ok, 2 usage, 3 nothing sent, 4 sending failed.\n");
}

static void print_entry(const ff802_mixer_entry *e)
{
    uint8_t m[FF802_MIXER_SYSEX_SIZE];
    char label[64], hex[64];
    size_t o = 0;
    ff802_mixer_entry_label(e, label, sizeof label);
    if (ff802_rme_sysex_reg(e->addr, e->value, m) != FF802_OK) {
        printf("  0x%04X = 0x%04X  %s  (cannot encode)\n", (unsigned)e->addr,
               (unsigned)e->value, label);
        return;
    }
    for (unsigned j = 0; j < FF802_MIXER_SYSEX_SIZE; j++)
        o += (size_t)snprintf(hex + o, sizeof hex - o, j ? " %02X" : "%02X", m[j]);
    printf("  0x%04X = 0x%04X  %-30s %s\n", (unsigned)e->addr, (unsigned)e->value, label, hex);
}

static void list_inputs(void)
{
    printf("front inputs of the Fireface 802 (Mic/Inst 9..12):\n"
           "input  Inst register  48 V register      gain\n");
    for (unsigned i = FF802_INPUT_FIRST; i <= FF802_INPUT_LAST; i++)
        printf("  %2u   0x%04X (0/1)    0x%04X (never)    front knob only\n", i,
               (unsigned)ff802_input_param_addr(i, FF802_INPUT_PARAM_INST),
               (unsigned)ff802_input_param_addr(i, FF802_INPUT_PARAM_48V));
    printf("Inst on: the input uses the TS jack (instrument); off: the XLR socket.\n"
           "Register status: from OSCMix and the FireWire protocol, not yet\n"
           "confirmed on the unit. State: not readable (see the TS LED).\n"
           "Capture: input 9..12 = capture channel 8..11 (measured), sources\n"
           "\"Analog Input 9\"..\"12\". Monitoring: mixer initialisation %s.\n",
           FF802_MIXER_INIT_ID);
}

static int confirm(void *user, const ff802_mixer_result *found)
{
    const ff802_mixer_entry *e = user;
#ifndef FF802_INPUT_SIM
    if (!isatty(STDIN_FILENO)) {
        printf("refused: --apply needs an interactive terminal\n");
        return 0;
    }
#endif
    char line[32];
    printf("\nAbout to switch Inst of input %u %s (register 0x%04X = %u) through MIDI\n"
           "port %d:%d '%s' (card %d). Turn the monitoring volume down: the source\n"
           "of the input changes between XLR and TS jack.\n"
           "Type SEND to send it (anything else aborts): ", (unsigned)e->source,
           e->value ? "ON" : "OFF", (unsigned)e->addr, (unsigned)e->value, found->client,
           found->port, found->port_name, found->card);
    fflush(stdout);
    char *got = fgets(line, sizeof line, stdin);
    if (!isatty(STDIN_FILENO))
        printf("\n");
    if (got == NULL)
        return 0;
    line[strcspn(line, "\n")] = '\0';
    return strcmp(line, "SEND") == 0;
}

static int parse_input(const char *s, unsigned *out)
{
    char *end = NULL;
    long v = strtol(s, &end, 10);
    if (end == s || *end != '\0' || v < (long)FF802_INPUT_FIRST || v > (long)FF802_INPUT_LAST)
        return -1;
    *out = (unsigned)v;
    return 0;
}

int main(int argc, char **argv)
{
    const char *conn = NULL;
    int list = 0, apply = 0, have_inst = 0, on = 0;
    unsigned input = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            usage(stdout);
            return EXIT_OK;
        } else if (strcmp(argv[i], "--version") == 0) {
#ifdef FF802_INPUT_SIM
            printf("ff802-input %s (SIMULATED MIDI backend)\n", FF802_VERSION);
#else
            printf("ff802-input %s (ALSA sequencer, register writes %s)\n", FF802_VERSION,
                   ff802_midi_seq_write_enabled() ? "enabled" : "disabled");
#endif
            return EXIT_OK;
        } else if (strcmp(argv[i], "--list") == 0 && !list) {
            list = 1;
        } else if (strcmp(argv[i], "--inst") == 0 && !have_inst && i + 2 < argc) {
            if (parse_input(argv[i + 1], &input) != 0) {
                fprintf(stderr, "ff802-input: input must be 9, 10, 11 or 12, not '%s'\n",
                        argv[i + 1]);
                return EXIT_USAGE;
            }
            if (strcmp(argv[i + 2], "on") == 0)
                on = 1;
            else if (strcmp(argv[i + 2], "off") == 0)
                on = 0;
            else {
                fprintf(stderr, "ff802-input: Inst must be 'on' or 'off', not '%s'\n",
                        argv[i + 2]);
                return EXIT_USAGE;
            }
            have_inst = 1;
            i += 2;
        } else if (strcmp(argv[i], "--apply") == 0 && !apply) {
            apply = 1;
        } else if (strcmp(argv[i], "--connection") == 0 && conn == NULL && i + 1 < argc) {
            conn = argv[++i];
        } else if (strcmp(argv[i], "--48v") == 0 || strcmp(argv[i], "--phantom") == 0) {
            fprintf(stderr, "ff802-input: refused: this program never switches 48 V phantom "
                    "power\n");
            return EXIT_USAGE;
        } else if (strcmp(argv[i], "--gain") == 0) {
            fprintf(stderr, "ff802-input: the gain of inputs 9..12 is set with the front "
                    "knobs; there is no known register for it\n");
            return EXIT_USAGE;
        } else {
            usage(stderr);
            return EXIT_USAGE;
        }
    }
    if (list == have_inst || (list && (apply || conn != NULL))) {
        usage(stderr);
        return EXIT_USAGE;
    }
    if (list) {
        list_inputs();
        return EXIT_OK;
    }

    ff802_mixer_entry e;
    if (ff802_input_inst_entry(input, on, &e) != 0 || !ff802_input_write_allowed(e.addr, e.value)) {
        printf("refused: no allowed register write; nothing sent\n");
        return EXIT_NOT_SENT;
    }

    ff802_auto_paths paths;
    ff802_midi_factory f;
    ff802_mixer_options o;
#ifdef FF802_INPUT_SIM
    const char *r = getenv("FF802_AUTO_ROOT");
    if (r == NULL || ff802_auto_paths_below(&paths, r) != 0) {
        fprintf(stderr, "ff802-input (sim): FF802_AUTO_ROOT must be an absolute path\n");
        return EXIT_USAGE;
    }
    sim_midi_setup(&paths, &f, &o);
#else
    ff802_auto_default_paths(&paths);
    f = ff802_midi_seq_factory();
    ff802_mixer_default_options(&o);
#endif
    o.list = &e;
    o.count = 1;
    o.passes = 1;
    o.dry_run = !apply;
    o.confirm = apply ? confirm : NULL;
    o.confirm_user = &e;

    printf("ff802-input %s: %s\n", FF802_VERSION, apply ? "apply" : "dry run");
    printf("register writes in this program: %s\n",
           f.write_enabled ? "compiled in" : "NOT compiled in");
    printf("1 message:\n");
    print_entry(&e);

    ff802_sysfs_dev d;
    unsigned n = 0;
    ff802_unit_status us = ff802_mixer_find_unit(paths.sysfs_root, conn, &d, &n);
    if (us != FF802_UNIT_FOUND) {
        printf("refused: %s; nothing sent\n", ff802_unit_status_str(us));
        return EXIT_NOT_SENT;
    }
    printf("connection %s: bus %u devnum %u ID %04x:%04x '%s' '%s' speed %s\n"
           "identity: %s\n", d.kernel_name, (unsigned)d.bus, (unsigned)d.devnum,
           (unsigned)d.vid, (unsigned)d.pid, d.manufacturer, d.product, d.speed,
           ff802_identity_str(ff802_sysfs_identify(&d)));

    int lock = ff802_auto_lock_existing(&paths);
    if (lock == -1) {
        printf("refused: cannot take the lock %s/lock; nothing sent\n", paths.run_dir);
        return EXIT_NOT_SENT;
    }
    if (lock == -2)
        printf("note: %s/lock not present (ff802-cc-auto never ran); no lock needed\n",
               paths.run_dir);

    ff802_mixer_result res;
    ff802_mixer_outcome out = ff802_mixer_run(paths.sysfs_root, &d, &f, &o, stdout, &res);
    if (lock >= 0)
        ff802_auto_unlock(lock);
    printf("result: %s: %s\n", ff802_mixer_outcome_str(out), res.detail);
    if (out == FF802_MIXER_DONE)
        printf("check the TS LED of input %u: it must be %s (nothing is read back)\n",
               input, on ? "ON" : "OFF");
    switch (out) {
    case FF802_MIXER_DONE:
    case FF802_MIXER_DRY_RUN:
        return EXIT_OK;
    case FF802_MIXER_INCOMPLETE:
        return EXIT_INCOMPLETE;
    default:
        return EXIT_NOT_SENT;
    }
}
