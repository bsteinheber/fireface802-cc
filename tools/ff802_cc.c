/*
 * ff802-cc: prepare the switch of an original RME Fireface 802 from
 * proprietary USB mode to class-compliant mode.
 *
 *   ff802-cc check    diagnose only: never claims the interface or sends data
 *   ff802-cc enable   send the CC enable command once, then reset the USB
 *                     hub port of the device (disable=1/0)
 *   ff802-cc disable  switch a unit in class-compliant mode back to
 *                     proprietary mode (USB-MIDI interface 3, as tested on
 *                     2026-11-19)
 *
 * The command word itself authorises the write: there is no interactive
 * confirmation (since 0.6.0) and no terminal is needed. All checks stay:
 * device identity and descriptors, the hub port (enable), the automation
 * state, running audio and interface 3 (disable), and a final re-check of
 * the same device right before the one transfer.
 *
 * With FF802_CC_SIM the same source is built as a test program with the
 * simulated USB backend and a fake sysfs/procfs below .
 */
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "ff802/auto_sysfs.h"
#include "ff802/cc_disable.h"
#include "ff802/cc_mode.h"
#include "ff802/cc_switch.h"
#include "ff802/detect.h"
#include "ff802/disable_check.h"
#include "ff802/usb_comm.h"
#include "ff802/usb_port.h"

#ifdef FF802_CC_SIM
#include <stdlib.h>
#include "sim_usb.h"
#endif

#ifndef FF802_VERSION
#define FF802_VERSION "unknown"
#endif
#ifndef FF802_GIT_REVISION
#define FF802_GIT_REVISION "unknown"
#endif
#ifndef FF802_BUILD_TYPE
#define FF802_BUILD_TYPE "unspecified"
#endif

static void usage(FILE *out)
{
    fprintf(out,
        "Usage: ff802-cc [--device BUS:ADDRESS] check\n"
        "       ff802-cc [--device BUS:ADDRESS] [--no-port-reset] enable\n"
        "       ff802-cc [--device BUS:ADDRESS] disable\n"
        "       ff802-cc --help | --version\n"
        "\n"
        "Commands:\n"
        "  check   Verify that an original Fireface 802 in proprietary mode is\n"
        "          present, that its USB descriptors match, that it can be\n"
        "          opened and that no kernel driver uses interface 1.\n"
        "          Never claims the interface and never sends data.\n"
        "  enable  Run the same checks, then send the\n"
        "          'enable class-compliant mode' command (01 00 44 BD) once to\n"
        "          bulk OUT endpoint 0x0C. Then it resets the USB hub port of\n"
        "          the device (sysfs disable=1, 2 s, disable=0; the port is\n"
        "          found and checked before anything is sent; needs root) and\n"
        "          waits for 0424:3fdd. With --no-port-reset: disconnect the\n"
        "          device by hand afterwards.\n"
        "  disable Switch a unit in class-compliant mode (0424:3fdd) back to\n"
        "          proprietary mode: checks the unit (exactly one original\n"
        "          Fireface 802, interface 3 = USB-MIDI with bulk OUT 0x07, bound\n"
        "          to snd-usb-audio), refuses while ff802-cc-auto is on or audio\n"
        "          is running, and sends the 16-byte\n"
        "          command once (libusb detaches snd-usb-audio from interface 3;\n"
        "          the ALSA card disappears). Then waits for 2a39:3fcd. Needs\n"
        "          root (sudo).\n"
        "\n"
        "Options:\n"
        "  --device BUS:ADDRESS  select a device as listed by ff802-detect\n"
        "                        (required if several are connected)\n"
        "  --no-port-reset       enable only: no USB hub port reset\n"
        "\n"
        "Exit status:\n"
        "  0 success, 1 no suitable device, 2 usage error,\n"
        "  3 precondition failed (nothing sent), 4 transfer failed,\n"
        "  5 not sent (the final re-check before sending failed, or writes\n"
        "    are disabled in this build),\n"
        "  6 transferred, but the new mode was not detected\n");
}


static void print_bytes(FILE *out, const uint8_t *b, size_t n)
{
    for (size_t i = 0; i < n; i++)
        fprintf(out, "%s%02X", i ? " " : "", b[i]);
}

/* Paths and USB backend: the real ones, or below $FF802_AUTO_ROOT (sim). */
static void cc_roots(ff802_dchk_roots *r)
{
#ifdef FF802_CC_SIM
    const char *root = getenv("FF802_AUTO_ROOT");
    memset(r, 0, sizeof *r);
    if (root == NULL || root[0] != '/' || ff802_auto_paths_below(&r->paths, root) != 0) {
        fprintf(stderr, "ff802-cc (sim): FF802_AUTO_ROOT must be an absolute path\n");
        exit(FF802_CC_EXIT_USAGE);
    }
    snprintf(r->proc_asound, sizeof r->proc_asound, "%s/proc/asound", root);
#else
    ff802_dchk_default_roots(r);
#endif
}

static ff802_usb_err cc_usb_open(const ff802_dchk_roots *r, ff802_usb_backend *be)
{
#ifdef FF802_CC_SIM
    return sim_usb_open(&r->paths, be);
#else
    (void)r;
    return ff802_usb_comm_init(be);
#endif
}

static void cc_usb_close(ff802_usb_backend *be)
{
#ifdef FF802_CC_SIM
    sim_usb_close(be);
#else
    ff802_usb_comm_exit(be);
#endif
}

static int cc_write_enabled(void)
{
#ifdef FF802_CC_SIM
    return 1;
#else
    return ff802_usb_comm_write_enabled();
#endif
}

/* enable: USB hub port reset after the transfer (hardware test 2026-11-19) */
typedef struct enable_ctx {
    int                    port_reset;  /* 0 with --no-port-reset */
    const ff802_sysfs_dev *dev;         /* sysfs entry checked before */
    const ff802_usb_port  *port;
} enable_ctx;

/*
 * Final step before the one transfer (ff802_sw_options.confirm): show what
 * is sent and check that the opened device is the one whose port was
 * checked. No user input. Returns 0 to send nothing.
 */
static int enable_final_check(void *user, const ff802_usb_dev *target,
                              const uint8_t cmd[FF802_REG_WORD_SIZE])
{
    const enable_ctx *c = user;
    char desc[160];

    ff802_format_device(target, ff802_classify(target->vid, target->pid),
                        desc, sizeof desc);
    printf("\nAbout to send the class-compliant enable command to:\n"
           "  %s\n"
           "  interface %u, bulk OUT endpoint 0x%02X, %u bytes: ",
           desc, (unsigned)FF802_USB_INTERFACE, (unsigned)FF802_USB_EP_OUT,
           (unsigned)FF802_REG_WORD_SIZE);
    print_bytes(stdout, cmd, FF802_REG_WORD_SIZE);
    if (c != NULL && c->port_reset)
        printf("\n\nAfter the transfer the USB hub port of the device is reset:\n"
               "  %s\n"
               "  disable=1, %u s, disable=0 (only this port). The device is\n"
               "  expected to come back as 0424:3fdd.\n"
               "The command is sent exactly once and is not retried.\n",
               c->port->dir, FF802_PORT_OFF_MS / 1000u);
    else
        printf("\n\nThe device is expected to switch only after the next USB\n"
               "disconnect or power cycle (no port reset: --no-port-reset).\n"
               "The command is sent exactly once and is not retried.\n");
    fflush(stdout);

    if (c != NULL && c->port_reset && !ff802_sysfs_matches_usb_dev(c->dev, target)) {
        fprintf(stderr, "ff802-cc: the selected device is not the one whose port was "
                        "checked; nothing sent\n");
        return 0;
    }
    return 1;
}

/*
 * Before an enable with port reset: the device that will be written and
 * its hub port, which must be writable (root). Nothing is sent otherwise.
 * Returns -1 if all is well, else the exit code.
 */
static int enable_preflight(const ff802_sw_options *opt, const char *sysfs,
                            ff802_sysfs_dev *dev, ff802_usb_port *port)
{
    size_t n = ff802_port_find_devices(sysfs, FF802_MODE_PROPRIETARY, opt->select_location,
                                       opt->bus, opt->address, dev);
    if (n != 1) {
        fprintf(stderr, "ff802-cc: %s\n", n == 0 ? ff802_sw_status_str(FF802_SW_NOT_FOUND)
                                                 : ff802_sw_status_str(FF802_SW_AMBIGUOUS));
        fprintf(stderr, "%s\nNothing was sent.\n",
                ff802_sw_status_hint(n == 0 ? FF802_SW_NOT_FOUND : FF802_SW_AMBIGUOUS));
        return FF802_CC_EXIT_NOT_FOUND;
    }
    ff802_port_status ps = ff802_port_resolve(sysfs, dev->kernel_name, port);
    if (ps != FF802_PORT_OK) {
        fprintf(stderr, "ff802-cc: %s: %s\nNothing was sent. Use --no-port-reset to send "
                        "anyway and disconnect the device by hand.\n",
                dev->kernel_name, ff802_port_status_str(ps));
        return FF802_CC_EXIT_CHECK_FAILED;
    }
    if (!ff802_port_writable(port)) {
        fprintf(stderr, "ff802-cc: the USB hub port %s cannot be written (root needed: "
                        "sudo).\nNothing was sent. Use --no-port-reset to send without "
                        "the port reset.\n", port->dir);
        return FF802_CC_EXIT_CHECK_FAILED;
    }
    printf("Fireface 802 in proprietary mode at %s (bus %03u, device %03u), hub port %s\n",
           dev->kernel_name, (unsigned)dev->bus, (unsigned)dev->devnum, port->dir);
    return -1;
}

/* After a successful enable transfer. Returns the exit code. */
static int enable_port_reset(const ff802_dchk_roots *roots, const ff802_sysfs_dev *dev)
{
    const char *sysfs = roots->paths.sysfs_root;
    const ff802_port_ops *ops = NULL;
#ifdef FF802_CC_SIM
    ff802_port_ops pops;
    ops = sim_port_setup(&roots->paths, dev->kernel_name, &pops);
#endif
    ff802_psw_result r;
    printf("Resetting the USB hub port: disable=1, %u s, disable=0 ...\n",
           FF802_PORT_OFF_MS / 1000u);
    fflush(stdout);
    ff802_psw_status st = ff802_port_switch(sysfs, dev, FF802_PORT_OFF_MS, FF802_PORT_WAIT_MS,
                                            FF802_MODE_CLASS_COMPLIANT, ops, &r);
    if (st == FF802_PSW_OK) {
        printf("Switched: %s is now %04x:%04x (bus %03u, device %03u), class-compliant "
               "mode.\n", r.found.kernel_name, (unsigned)r.found.vid, (unsigned)r.found.pid,
               (unsigned)r.found.bus, (unsigned)r.found.devnum);
        return FF802_CC_EXIT_OK;
    }
    fprintf(stderr, "ff802-cc: %s", ff802_psw_status_str(st));
    if (st == FF802_PSW_PORT)
        fprintf(stderr, " (%s)", ff802_port_status_str(r.port_status));
    fprintf(stderr, "\n");
    if (st == FF802_PSW_NOT_RESET)
        fprintf(stderr, "Writing 1 to %s/disable failed: %s.\n", r.port.dir,
                strerror(r.cycle.err_disable));
    if (st == FF802_PSW_NOT_REENABLED)
        fprintf(stderr, "IMPORTANT: writing 0 to %s/disable failed (%s); the port may "
                        "stay disabled. Re-enable it as root:\n"
                        "  echo 0 | sudo tee %s/disable\n", r.port.dir,
                strerror(r.cycle.err_enable), r.port.dir);
    if (st == FF802_PSW_OTHER_MODE)
        fprintf(stderr, "The device came back as %04x:%04x.\n", (unsigned)r.found.vid,
                (unsigned)r.found.pid);
    fprintf(stderr, "The command was transferred; nothing was retried. If the device is "
                    "not in class-compliant mode, disconnect and reconnect it by hand and "
                    "check with ff802-detect.\n");
    return FF802_CC_EXIT_SWITCH_UNCONFIRMED;
}

static void print_result(const ff802_sw_options *opt,
                         const ff802_sw_result *res, int port_reset)
{
    if (res->status == FF802_SW_OK) {
        if (opt->action == FF802_SW_CHECK) {
            uint8_t cmd[FF802_REG_WORD_SIZE];
            ff802_cc_command(true, cmd);
            printf("\nCheck passed. 'enable' would send: ");
            print_bytes(stdout, cmd, sizeof cmd);
            printf("\nUSB writes in this build: %s\n",
                   cc_write_enabled() ? "enabled" : "disabled");
        } else if (port_reset) {
            printf("\nCommand transferred (%zu bytes).\n", res->transferred);
        } else {
            printf("\nCommand transferred (%zu bytes).\n"
                   "Next: disconnect the device (or power-cycle it), reconnect\n"
                   "and run ff802-detect. In class-compliant mode it is\n"
                   "expected to appear as 0424:3fdd.\n", res->transferred);
        }
        if (res->release_failed)
            fprintf(stderr, "Warning: releasing interface 1 failed: %s\n",
                    ff802_usb_err_str(res->release_err));
        return;
    }

    fflush(stdout);   /* keep progress log and error in order */
    fprintf(stderr, "\nff802-cc: %s", ff802_sw_status_str(res->status));
    if (res->status == FF802_SW_UNEXPECTED_LAYOUT)
        fprintf(stderr, ": %s", ff802_layout_status_str(res->layout));
    else if (res->usb_err != FF802_USB_OK)
        fprintf(stderr, " (%s)", ff802_usb_err_str(res->usb_err));
    fprintf(stderr, "\n");
    if (res->write_attempted)
        fprintf(stderr, "Bytes reported as transferred: %zu of %u\n",
                res->transferred, (unsigned)FF802_REG_WORD_SIZE);
    const char *hint = ff802_sw_status_hint(res->status);
    if (res->status == FF802_SW_DISCONNECTED &&
        res->failed_step == FF802_STEP_OPEN)
        hint = "The device node could not be opened: either the device was "
               "unplugged, or /dev/bus/usb is not available (e.g. inside a "
               "container without USB access).";
    if (res->status == FF802_SW_ACCESS_DENIED)
        hint = "No write access to the USB device node. Run ff802-cc with sudo, "
               "as in the tested procedure (enable also needs root for the USB "
               "hub port reset). The project installs no udev rule for this "
               "(see docs/usb_comm.md).";
    if (hint != NULL)
        fprintf(stderr, "%s\n", hint);
    if (res->release_failed)
        fprintf(stderr, "Warning: releasing interface 1 failed: %s\n",
                ff802_usb_err_str(res->release_err));
}

/* --- disable: class-compliant -> proprietary mode --------------------------
 * Reproduces the transfer of the hardware test 2026-11-19 (interface 3,
 * bulk OUT 0x07, 16 bytes, libusb auto-detach of snd-usb-audio, timeout
 * 3000 ms, once). Needs root (sudo), like the tested script. */

#define DISABLE_WAIT_MS 10000u

typedef struct dis_ctx {
    const ff802_dchk_roots  *roots;
    const ff802_dchk_target *target;
} dis_ctx;

/* Final step before the transfer: show it, then check everything again. */
static int disable_final_check(void *user, const ff802_usb_dev *target,
                               const uint8_t *data, size_t len)
{
    dis_ctx *c = user;
    char desc[160], why[256];
    uint8_t want[FF802_CC_DISABLE_MIDI_SIZE];

    if (len != sizeof want || ff802_cc_disable_midi(want) != FF802_OK ||
        memcmp(data, want, sizeof want) != 0) {
        fprintf(stderr, "ff802-cc: unexpected command bytes; nothing sent\n");
        return 0;
    }
    ff802_format_device(target, ff802_classify(target->vid, target->pid),
                        desc, sizeof desc);
    printf("\nAbout to send the 'leave class-compliant mode' command to:\n"
           "  %s\n"
           "  interface %u, bulk OUT endpoint 0x%02X, %zu bytes: ",
           desc, (unsigned)FF802_DIS_INTERFACE, (unsigned)FF802_DIS_EP_OUT, len);
    print_bytes(stdout, data, len);
    printf("\n\nlibusb first detaches snd-usb-audio from interface 3: the ALSA card\n"
           "of the Fireface (all outputs and the input) disappears at once. The\n"
           "unit is then expected to switch to proprietary mode (2a39:3fcd)\n"
           "without a USB reset. The command is sent exactly once and is not\n"
           "retried.\n");
    fflush(stdout);

    /* Everything again, right before the claim. */
    ff802_dchk_target now;
    ff802_dchk_status st = ff802_disable_check(c->roots, 1, c->target->dev.bus,
                                               c->target->dev.devnum, &now,
                                               why, sizeof why);
    if (st != FF802_DCHK_OK) {
        fprintf(stderr, "ff802-cc: %s%s%s; nothing sent\n", ff802_dchk_status_str(st),
                why[0] ? ": " : "", why);
        return 0;
    }
    if (!ff802_sysfs_same_connection(&now.dev, &c->target->dev) ||
        !ff802_sysfs_matches_usb_dev(&now.dev, target)) {
        fprintf(stderr, "ff802-cc: the device changed after the check; nothing sent\n");
        return 0;
    }
    return 1;
}

static void print_disable_result(const ff802_sw_result *res)
{
    if (res->status == FF802_SW_OK) {
        printf("\nCommand transferred (%zu bytes).\n", res->transferred);
        if (res->release_failed)
            printf("Note: releasing interface 3 reported '%s' (expected once the "
                   "unit has left class-compliant mode).\n",
                   ff802_usb_err_str(res->release_err));
        return;
    }
    fflush(stdout);
    fprintf(stderr, "\nff802-cc: %s", ff802_disable_status_str(res->status));
    if (res->status == FF802_SW_UNEXPECTED_LAYOUT)
        fprintf(stderr, ": %s", ff802_disable_layout_str(res->layout));
    else if (res->usb_err != FF802_USB_OK)
        fprintf(stderr, " (%s)", ff802_usb_err_str(res->usb_err));
    fprintf(stderr, "\n");
    if (res->write_attempted)
        fprintf(stderr, "Bytes reported as transferred: %zu of %u\n",
                res->transferred, (unsigned)FF802_CC_DISABLE_MIDI_SIZE);
    const char *hint = ff802_sw_status_hint(res->status);
    if (res->status == FF802_SW_ACCESS_DENIED)
        hint = "Run it with sudo, as the tested procedure did.";
    else if (res->status == FF802_SW_NOT_FOUND)
        hint = "Check with ff802-detect.";
    if (hint != NULL)
        fprintf(stderr, "%s\n", hint);
    if (res->release_failed)
        fprintf(stderr, "Releasing interface 3 failed: %s\n",
                ff802_usb_err_str(res->release_err));
}

static int cmd_disable(const ff802_sw_options *opt)
{
    ff802_dchk_roots roots;
    ff802_dchk_target t;
    char why[256];

    cc_roots(&roots);
    ff802_dchk_status st = ff802_disable_check(&roots, opt->select_location, opt->bus,
                                               opt->address, &t, why, sizeof why);
    if (st != FF802_DCHK_OK) {
        fprintf(stderr, "ff802-cc: %s%s%s\nNothing was sent.\n", ff802_dchk_status_str(st),
                why[0] ? ": " : "", why);
        return (st == FF802_DCHK_NOT_FOUND || st == FF802_DCHK_AMBIGUOUS)
                   ? FF802_CC_EXIT_NOT_FOUND : FF802_CC_EXIT_CHECK_FAILED;
    }
    printf("Fireface 802 in class-compliant mode at %s (bus %03u, device %03u), "
           "ALSA card %d; interface 3 bound to snd-usb-audio; automation off.\n",
           t.dev.kernel_name, (unsigned)t.dev.bus, (unsigned)t.dev.devnum, t.card);

    ff802_usb_backend be;
    ff802_usb_err e = cc_usb_open(&roots, &be);
    if (e != FF802_USB_OK) {
        fprintf(stderr, "ff802-cc: libusb initialisation failed: %s\n",
                ff802_usb_err_str(e));
        return FF802_CC_EXIT_CHECK_FAILED;
    }
#ifdef FF802_CC_SIM
    sim_usb_allow_detach_claim(&be);
#else
    ff802_usb_comm_allow_detach_claim(&be);
#endif
    dis_ctx ctx = { .roots = &roots, .target = &t };
    ff802_dis_options dopt = { .select_location = 1, .bus = t.dev.bus,
                               .address = t.dev.devnum,
                               .confirm = disable_final_check, .confirm_user = &ctx };
    ff802_sw_result res;
    ff802_disable_run(&be, &dopt, stdout, &res);
    cc_usb_close(&be);
    print_disable_result(&res);
    if (res.status != FF802_SW_OK)
        return ff802_sw_exit_code(res.status);

    printf("Waiting up to %u s for proprietary mode (2a39:3fcd) at %s ...\n",
           DISABLE_WAIT_MS / 1000u, t.dev.kernel_name);
    fflush(stdout);
    ff802_sysfs_dev found;
    ff802_wait_status ws = ff802_port_wait_mode(roots.paths.sysfs_root, t.dev.kernel_name,
                                                FF802_MODE_PROPRIETARY, DISABLE_WAIT_MS,
                                                NULL, &found);
    if (ws == FF802_WAIT_OK) {
        printf("Switched: %s is now %04x:%04x (bus %03u, device %03u), proprietary mode.\n",
               found.kernel_name, (unsigned)found.vid, (unsigned)found.pid,
               (unsigned)found.bus, (unsigned)found.devnum);
        return FF802_CC_EXIT_OK;
    }
    if (ws == FF802_WAIT_OTHER)
        fprintf(stderr, "ff802-cc: after %u s %s is %04x:%04x, not 2a39:3fcd.\n",
                DISABLE_WAIT_MS / 1000u, t.dev.kernel_name, (unsigned)found.vid,
                (unsigned)found.pid);
    else
        fprintf(stderr, "ff802-cc: no device at %s after %u s.\n", t.dev.kernel_name,
                DISABLE_WAIT_MS / 1000u);
    fprintf(stderr, "The command was transferred, but the switch was not confirmed. "
                    "Check with ff802-detect; nothing was retried.\n");
    return FF802_CC_EXIT_SWITCH_UNCONFIRMED;
}

int main(int argc, char **argv)
{
    ff802_sw_options opt;
    const char *command = NULL;
    int no_port_reset = 0;

    memset(&opt, 0, sizeof opt);

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0) {
            usage(stdout);
            return FF802_CC_EXIT_OK;
        }
        if (strcmp(a, "-V") == 0 || strcmp(a, "--version") == 0) {
            printf("ff802-cc %s (git %s, %s, USB writes %s)\n", FF802_VERSION,
                   FF802_GIT_REVISION, FF802_BUILD_TYPE,
                   cc_write_enabled() ? "enabled" : "disabled");
            return FF802_CC_EXIT_OK;
        }
        if (strcmp(a, "--device") == 0) {
            if (i + 1 >= argc ||
                ff802_parse_location(argv[i + 1], &opt.bus, &opt.address) != 0) {
                fprintf(stderr, "ff802-cc: --device expects BUS:ADDRESS, "
                                "e.g. 3:18\n");
                return FF802_CC_EXIT_USAGE;
            }
            opt.select_location = 1;
            i++;
            continue;
        }
        if (strcmp(a, "--no-port-reset") == 0) {
            no_port_reset = 1;
            continue;
        }
        if (command == NULL && (strcmp(a, "check") == 0 ||
                                strcmp(a, "enable") == 0 ||
                                strcmp(a, "disable") == 0)) {
            command = a;
            continue;
        }
        fprintf(stderr, "ff802-cc: unexpected argument '%s'\n\n", a);
        usage(stderr);
        return FF802_CC_EXIT_USAGE;
    }

    if (command == NULL) {
        usage(stderr);
        return FF802_CC_EXIT_USAGE;
    }

    if (no_port_reset && strcmp(command, "enable") != 0) {
        fprintf(stderr, "ff802-cc: --no-port-reset is only valid with 'enable'\n");
        return FF802_CC_EXIT_USAGE;
    }

    if (strcmp(command, "disable") == 0)
        return cmd_disable(&opt);

    ff802_dchk_roots roots;
    cc_roots(&roots);
    const char *sysfs = roots.paths.sysfs_root;
    ff802_sysfs_dev dev;
    ff802_usb_port port;
    enable_ctx ectx = { .port_reset = 0, .dev = &dev, .port = &port };
    memset(&dev, 0, sizeof dev);
    memset(&port, 0, sizeof port);

    if (strcmp(command, "enable") == 0) {
        if (!no_port_reset) {
            int rc = enable_preflight(&opt, sysfs, &dev, &port);
            if (rc >= 0)
                return rc;
            ectx.port_reset = 1;
        }
        opt.action = FF802_SW_ENABLE_CC;
        opt.confirm = enable_final_check;
        opt.confirm_user = &ectx;
    } else {
        opt.action = FF802_SW_CHECK;
    }

    ff802_usb_backend be;
    ff802_usb_err e = cc_usb_open(&roots, &be);
    if (e != FF802_USB_OK) {
        fprintf(stderr, "ff802-cc: libusb initialisation failed: %s\n",
                ff802_usb_err_str(e));
        return FF802_CC_EXIT_CHECK_FAILED;
    }

    ff802_sw_result res;
    ff802_switch_run(&be, &opt, stdout, &res);
    cc_usb_close(&be);

    print_result(&opt, &res, ectx.port_reset);
    if (res.status == FF802_SW_OK && opt.action == FF802_SW_ENABLE_CC && ectx.port_reset)
        return enable_port_reset(&roots, &dev);
    return ff802_sw_exit_code(res.status);
}
