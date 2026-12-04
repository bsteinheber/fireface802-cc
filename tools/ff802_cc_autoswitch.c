/*
 * ff802-cc-autoswitch: non-interactive CC enable for ONE USB connection,
 * started only by ff802-cc-auto@.service or ff802-cc-auto-enable@.service
 * (T4).
 *
 *   ff802-cc-autoswitch --service <kernel name>:<busnum>:<devnum>
 *   ff802-cc-autoswitch --service <kernel name>
 *   ff802-cc-autoswitch --status | --mixer-status
 *   ff802-cc-autoswitch --help | --version
 *
 * --service refuses to run unless started by systemd (INVOCATION_ID) as
 * root; the automation must be on (ff802-cc-auto on). It is installed in
 * /usr/libexec, not in PATH. For manual use there is ff802-cc enable
 * with its interactive confirmation. In class-compliant mode it also runs
 * the mixer initialisation if "ff802-cc-auto mixer-init on" (independent
 * of the automation mode).
 *
 * --status and --mixer-status are read only: sysfs, state and run
 * files. No USB or ALSA access.
 *
 * Built twice from this file: the installed program (libusb backend, ALSA
 * sequencer backend) and, with FF802_AUTO_SIM, a test program with
 * simulated backends that links neither libusb nor libasound and works
 * only below $FF802_AUTO_ROOT.
 */
#define _POSIX_C_SOURCE 200809L

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "ff802/auto_state.h"
#include "ff802/auto_switch.h"
#include "ff802/auto_sysfs.h"
#include "ff802/mixer_init.h"

#ifndef FF802_HAVE_MIXER_SEQ
#define FF802_HAVE_MIXER_SEQ 0
#endif

#ifdef FF802_AUTO_SIM
#include "sim_midi.h"
#include "sim_usb.h"
#define WRITES_ENABLED() 1
static int mixer_writes_enabled(void)
{
    const char *v = getenv("FF802_SIM_MIXER_WRITE");
    return v == NULL || strcmp(v, "0") != 0;
}
#else
#include "ff802/usb_comm.h"
#define WRITES_ENABLED() ff802_usb_comm_write_enabled()
#if FF802_HAVE_MIXER_SEQ
#include "ff802/midi_seq_alsa.h"
static int mixer_writes_enabled(void) { return ff802_midi_seq_write_enabled(); }
#else
static int mixer_writes_enabled(void) { return 0; }
#endif
#endif

static const char *mixer_backend_str(void)
{
#if !defined(FF802_AUTO_SIM) && !FF802_HAVE_MIXER_SEQ
    return "not available (built without alsa-lib)";
#else
    return mixer_writes_enabled() ? "enabled" : "disabled";
#endif
}

#ifndef FF802_VERSION
#define FF802_VERSION "unknown"
#endif

static void usage(FILE *out)
{
    fprintf(out,
        "Usage: ff802-cc-autoswitch --service <kernel name>:<busnum>:<devnum>\n"
        "       ff802-cc-autoswitch --service <kernel name>\n"
        "       ff802-cc-autoswitch --status | --mixer-status\n"
        "       ff802-cc-autoswitch --help | --version\n"
        "\n"
        "Internal program of ff802-cc-auto (T4), started by\n"
        "ff802-cc-auto@.service (class-compliant connection) or\n"
        "ff802-cc-auto-enable@.service (proprietary connection) for one USB\n"
        "connection of an original RME Fireface 802. Use 'ff802-cc-auto\n"
        "status' instead.\n"
        "\n"
        "  --service       handle one connection: if the automation is on and\n"
        "                  the device is a Fireface 802 in proprietary mode,\n"
        "                  send the class-compliant enable command once, then\n"
        "                  reset its USB hub port (as ff802-cc enable) and\n"
        "                  check that it comes back in class-compliant mode;\n"
        "                  in class-compliant mode, initialise the mixer if\n"
        "                  'ff802-cc-auto mixer-init on'. Only when started by\n"
        "                  systemd as root.\n"
        "  --status        read-only report (sysfs, state); no USB access.\n"
        "  --mixer-status  read-only report of the mixer initialisation.\n"
        "\n"
        "Exit status (--service): 0 off/handled/CC mode/sent/switched/mixer\n"
        "done, 2 usage or not started by systemd, 3 nothing sent (refused or\n"
        "failed before the write; also a mixer initialisation that sent\n"
        "nothing), 4 write failed (device state unknown; also a mixer\n"
        "initialisation that stopped while sending), 5 sent, but the port\n"
        "reset did not end in class-compliant mode.\n");
}

static int get_paths(ff802_auto_paths *p)
{
#ifdef FF802_AUTO_SIM
    const char *root = getenv("FF802_AUTO_ROOT");
    if (root == NULL || ff802_auto_paths_below(p, root) != 0) {
        fprintf(stderr, "ff802-cc-autoswitch (sim): FF802_AUTO_ROOT must be "
                        "an absolute path\n");
        return -1;
    }
#else
    ff802_auto_default_paths(p);
#endif
    return 0;
}

/* --- backend factory ------------------------------------------------------ */
#ifdef FF802_AUTO_SIM
static ff802_usb_err fac_open(void *ctx, ff802_usb_backend *be)
{
    return sim_usb_open((const ff802_auto_paths *)ctx, be);
}
static void fac_close(void *ctx, ff802_usb_backend *be)
{
    (void)ctx;
    sim_usb_close(be);
}
#else
static ff802_usb_err fac_open(void *ctx, ff802_usb_backend *be)
{
    (void)ctx;
    return ff802_usb_comm_init(be);
}
static void fac_close(void *ctx, ff802_usb_backend *be)
{
    (void)ctx;
    ff802_usb_comm_exit(be);
}
#endif

/* --- --status ------------------------------------------------------------- */
static void print_file(const char *dir, const char *name, const char *title)
{
    char path[FF802_AUTO_PATH_MAX + 32u];
    char line[256];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        printf("%s: none\n", title);
        return;
    }
    printf("%s:\n", title);
    while (fgets(line, sizeof line, f) != NULL)
        printf("  %s", line);
    fclose(f);
}

static int handled_before(const ff802_auto_paths *p, const ff802_sysfs_dev *d)
{
    char path[FF802_AUTO_PATH_MAX + 64u];
    snprintf(path, sizeof path, "%s/attempts/%s_%u_%u", p->run_dir,
             d->kernel_name, (unsigned)d->bus, (unsigned)d->devnum);
    return access(path, F_OK) == 0;
}

static int run_status(const ff802_auto_paths *p)
{
    char dir[FF802_AUTO_PATH_MAX + 32u];
    ff802_auto_mode mode = ff802_auto_read_mode(p);
    unsigned found = 0;

    printf("automation: %s (%s/mode)\n", ff802_auto_mode_str(mode), p->state_dir);
    printf("USB writes in this build: %s\n", WRITES_ENABLED() ? "enabled" : "disabled");
    snprintf(dir, sizeof dir, "%s/bus/usb/devices", p->sysfs_root);
    DIR *dh = opendir(dir);
    if (dh == NULL) {
        printf("cannot read %s\n", dir);
        return 1;
    }
    struct dirent *de;
    while ((de = readdir(dh)) != NULL) {
        ff802_sysfs_dev d;
        if (!ff802_sysfs_valid_name(de->d_name) ||
            ff802_sysfs_read(p->sysfs_root, de->d_name, &d) != FF802_SYSFS_OK)
            continue;
        if (!((d.vid == 0x2A39u && d.pid == 0x3FCDu) ||
              (d.vid == 0x0424u && d.pid == 0x3FDDu)))
            continue;
        found++;
        ff802_identity id = ff802_sysfs_identify(&d);
        printf("device %s: bus %u devnum %u ID %04x:%04x manufacturer '%s' "
               "product '%s' speed %s\n  identity: %s\n", d.kernel_name,
               (unsigned)d.bus, (unsigned)d.devnum, (unsigned)d.vid,
               (unsigned)d.pid, d.manufacturer, d.product, d.speed,
               ff802_identity_str(id));
        if (id == FF802_ID_PROPRIETARY)
            printf("  automation: %s\n",
                   mode != FF802_AUTO_MODE_ON ? "off, nothing will be sent" :
                   handled_before(p, &d) ? "this connection was handled already "
                                           "(reconnect for a new attempt)" :
                   "would send the CC enable command and reset the USB port on the "
                   "next connection event");
        else if (id == FF802_ID_CLASS_COMPLIANT)
            printf("  automation: nothing to do (class-compliant mode)\n"
                   "  mixer init: %s\n",
                   ff802_auto_read_mixer_mode(p) == FF802_AUTO_MODE_ON
                       ? "on, sets the " FF802_MIXER_INIT_ID " registers on the next connection event"
                       : "off, the mixer is not changed");
        else
            printf("  automation: refused (not identified as an original "
                   "Fireface 802)\n");
    }
    closedir(dh);
    if (found == 0)
        printf("device: no Fireface 802 connected (2a39:3fcd or 0424:3fdd)\n");
    print_file(p->run_dir, "pending", "pending switch (not yet seen in class-compliant mode)");
    print_file(p->run_dir, "reset-blocked", "automatic port reset blocked until reboot or "
               "ff802-cc-auto on");
    print_file(p->run_dir, "last-result", "last result");
    print_file(p->run_dir, "event", "last notification event");
    printf("mixer init: %s (%s/mixer-init)\n",
           ff802_auto_mode_str(ff802_auto_read_mixer_mode(p)), p->state_dir);
    printf("mixer writes in this build: %s\n", mixer_backend_str());
    print_file(p->run_dir, "mixer-result", "last mixer initialisation");
    return 0;
}

static int run_mixer_status(const ff802_auto_paths *p)
{
    ff802_auto_mode m = ff802_auto_read_mixer_mode(p);
    printf("mixer init: %s (%s/mixer-init)\n", ff802_auto_mode_str(m), p->state_dir);
    printf("mixer writes in this build: %s\n", mixer_backend_str());
    if (m == FF802_AUTO_MODE_ON)
        printf("on every connection in class-compliant mode (configuration %s,\n"
               "%u registers, sent twice):\n"
               "  Playback 1..12 -> Output 1..12 (only the same number): 0 dB\n"
               "  the other 132 routings of the 12 x 12 playback matrix\n"
               "    (Playback p -> Output o, p != o): off\n"
               "  volumes of Output 1..12 (Analog 1-8, Phones 9-12): 0 dB\n"
               "  Input 9..12 (Mic/Inst) -> Output 1..12: 30 %% each (direct monitoring)\n"
               "not changed: other mixer routings (Playback and Outputs 13..30, line\n"
               "inputs 1..8), Inst, gain and 48 V\n", FF802_MIXER_INIT_ID,
               FF802_MIXER_INIT_COUNT);
    else
        printf("the mixer of the Fireface 802 is not changed\n");
    print_file(p->run_dir, "mixer-result", "last mixer initialisation");
    print_file(p->run_dir, "mixer-event", "last mixer notification event");
    return 0;
}

int main(int argc, char **argv)
{
    ff802_auto_paths paths;

    if (argc == 2 && (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0)) {
        usage(stdout);
        return 0;
    }
    if (argc == 2 && (strcmp(argv[1], "--version") == 0 || strcmp(argv[1], "-V") == 0)) {
        printf("ff802-cc-autoswitch %s (USB writes %s, mixer writes %s%s)\n", FF802_VERSION,
               WRITES_ENABLED() ? "enabled" : "disabled", mixer_backend_str(),
#ifdef FF802_AUTO_SIM
               ", SIMULATED backend"
#else
               ""
#endif
               );
        return 0;
    }
    if (argc == 2 && strcmp(argv[1], "--status") == 0) {
        if (get_paths(&paths) != 0)
            return FF802_AUTO_EXIT_USAGE;
        return run_status(&paths);
    }
    if (argc == 2 && strcmp(argv[1], "--mixer-status") == 0) {
        if (get_paths(&paths) != 0)
            return FF802_AUTO_EXIT_USAGE;
        return run_mixer_status(&paths);
    }
    if (argc != 3 || strcmp(argv[1], "--service") != 0) {
        usage(stderr);
        return FF802_AUTO_EXIT_USAGE;
    }

    /* Guard against unintended use: only as the systemd service. */
    const char *inv = getenv("INVOCATION_ID");
    if (inv == NULL || inv[0] == '\0') {
        fprintf(stderr, "ff802-cc-autoswitch: --service is only started by "
                        "ff802-cc-auto@.service (systemd); nothing done. For "
                        "manual use: ff802-cc enable.\n");
        return FF802_AUTO_EXIT_USAGE;
    }
#ifndef FF802_AUTO_SIM
    if (geteuid() != 0) {
        fprintf(stderr, "ff802-cc-autoswitch: --service runs as the system "
                        "service only; nothing done.\n");
        return FF802_AUTO_EXIT_USAGE;
    }
#endif

    ff802_auto_event ev;
    /* ff802-cc-auto@<k>:<bus>:<devnum> or ff802-cc-auto-enable@<k> */
    int parsed = strchr(argv[2], ':') != NULL ? ff802_auto_parse_instance(argv[2], &ev)
                                              : ff802_auto_parse_port_instance(argv[2], &ev);
    if (parsed != 0) {
        fprintf(stderr, "ff802-cc-autoswitch: invalid connection '%s' "
                        "(expected <kernel name>:<busnum>:<devnum> or <kernel name>); "
                        "nothing done.\n", argv[2]);
        return FF802_AUTO_EXIT_USAGE;
    }
    if (get_paths(&paths) != 0)
        return FF802_AUTO_EXIT_USAGE;

    ff802_auto_backend_factory fac = { .ctx = &paths, .open = fac_open,
                                       .close = fac_close };
#if defined(FF802_AUTO_SIM)
    ff802_midi_factory midi;
    ff802_mixer_options mopt;
    sim_midi_setup(&paths, &midi, &mopt);
    /* the service sends the list twice (see below); short pause in tests */
    mopt.passes = 2;
    const char *rep = getenv("FF802_SIM_MIXER_REPEAT_MS");
    mopt.repeat_ms = rep != NULL ? (unsigned)strtoul(rep, NULL, 10) : 20u;
    fac.midi = &midi;
    fac.mixer_opt = &mopt;
    ff802_port_ops pops;
    fac.port_ops = sim_port_setup(&paths, ev.kernel_name, &pops);
#elif FF802_HAVE_MIXER_SEQ
    ff802_midi_factory midi = ff802_midi_seq_factory();
    /*
     * The service sends the whole list twice, FF802_MIXER_REPEAT_MS apart:
     * right after power-on, part of a single pass had no effect on the
     * unit, reproducibly (Playback 9..12 -> Phones), while the same list
     * sent later always did (integration test v3, 2026-11-23).
     */
    ff802_mixer_options mopt;
    ff802_mixer_default_options(&mopt);
    mopt.passes = 2;
    fac.midi = &midi;
    fac.mixer_opt = &mopt;
#endif
    ff802_auto_result res;
    (void)ff802_auto_handle(&paths, &ev, &fac, stderr, &res);
    return ff802_auto_result_exit_code(&res);
}
