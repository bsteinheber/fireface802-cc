/*
 * Mixer initialisation flow (ff802_mixer_run) against the fake sysfs tree
 * and the in-memory MIDI backend of fake_midi.h.
 */
#include "auto_fixture.h"

#include "fake_midi.h"
#include "ff802/input_ctl.h"
#include "ff802/mixer_run.h"
#include "test_common.h"

#define PORT "3-2.4.1.1.3"

static void mkdirs(fixture *fx, const char *rel)
{
    char cmd[512];
    snprintf(cmd, sizeof cmd, "mkdir -p -- '%s/%s'", fx->paths.sysfs_root, rel);
    if (system(cmd) != 0)
        exit(2);
}

static void card1(fixture *fx)
{
    mkdirs(fx, "bus/usb/devices/" PORT "/" PORT ":1.0/sound/card1/midiC1D0");
}

static ff802_sysfs_dev snapshot(fixture *fx)
{
    ff802_sysfs_dev d;
    if (ff802_sysfs_read(fx->paths.sysfs_root, PORT, &d) != FF802_SYSFS_OK)
        exit(2);
    return d;
}

static ff802_mixer_options fast(void)
{
    ff802_mixer_options o = { .timeout_ms = 1000, .poll_ms = 100, .gap_ms = 1 };
    return o;
}

static ff802_mixer_outcome run(fixture *fx, fake_midi *m, ff802_mixer_result *r)
{
    ff802_sysfs_dev d = snapshot(fx);
    ff802_midi_factory f = fake_midi_factory(m);
    ff802_mixer_options o = fast();
    return ff802_mixer_run(fx->paths.sysfs_root, &d, &f, &o, NULL, r);
}

static void test_done(void)
{
    fixture fx; fake_midi m; ff802_mixer_result r;
    fx_init(&fx); fx_ff802_cc(&fx, 19); card1(&fx);
    fake_midi_init(&m, 1, 20);

    CHECK(run(&fx, &m, &r) == FF802_MIXER_DONE);
    CHECK(r.outcome == FF802_MIXER_DONE && r.written == 204 && r.card == 1);
    CHECK(r.client == 20 && r.port == 1);
    CHECK(strcmp(r.port_name, "Fireface 802 (24047128) Port 2") == 0);
    CHECK(m.n_open == 1 && m.n_close == 1 && m.n_connect == 1);
    CHECK(m.conn_client == 20 && m.conn_port == 1);
    CHECK(m.n_sent == 204);
    /* exactly the table, in order */
    const ff802_mixer_entry *t = ff802_mixer_init_table();
    for (unsigned i = 0; i < 204u; i++) {
        uint8_t want[12];
        CHECK(ff802_rme_sysex_reg(t[i].addr, t[i].value, want) == FF802_OK);
        CHECK_BYTES(m.sent[i], want, 12);
    }
    /* 1 ms between messages, no waiting for card or port */
    CHECK(m.n_sleep == 203 && m.slept_ms == 203);
    CHECK(strstr(r.detail, "204 registers sent to MIDI port 20:1") != NULL);
    CHECK(strcmp(ff802_mixer_outcome_str(r.outcome), "done") == 0);
    CHECK(!ff802_mixer_outcome_failed(r.outcome));

    /* a second run writes the same absolute values again (idempotent) */
    fake_midi m2;
    fake_midi_init(&m2, 1, 20);
    CHECK(run(&fx, &m2, &r) == FF802_MIXER_DONE);
    CHECK(m2.n_sent == 204 && memcmp(m.sent, m2.sent, sizeof m.sent) == 0);
    fx_done(&fx);
}

/* the sound card appears after 3 polls, the sequencer port after 2 lists */
static fixture *g_fx;
static void appear_on_third_sleep(fake_midi *m)
{
    if (m->n_sleep == 3)
        card1(g_fx);
}

static void test_waits(void)
{
    fixture fx; fake_midi m; ff802_mixer_result r;
    fx_init(&fx); fx_ff802_cc(&fx, 19);
    fake_midi_init(&m, 1, 20);
    g_fx = &fx;
    m.on_sleep = appear_on_third_sleep;
    m.ports_after_lists = 2;
    CHECK(run(&fx, &m, &r) == FF802_MIXER_DONE);
    CHECK(m.n_list == 3 && m.n_sent == 204);
    CHECK(m.slept_ms == 300 + 200 + 203);
    fx_done(&fx);
}

static void test_no_port(void)
{
    fixture fx; fake_midi m; ff802_mixer_result r;

    /* no sound card: timeout, backend never opened */
    fx_init(&fx); fx_ff802_cc(&fx, 19);
    fake_midi_init(&m, 1, 20);
    CHECK(run(&fx, &m, &r) == FF802_MIXER_NO_PORT);
    CHECK(m.n_open == 0 && m.n_sent == 0 && m.slept_ms == 1000);
    CHECK(strstr(r.detail, "no sound card with MIDI device") != NULL);
    CHECK(strstr(r.detail, "nothing sent") != NULL);
    CHECK(ff802_mixer_outcome_failed(r.outcome));

    /* card, but no sequencer client of it */
    card1(&fx);
    fake_midi_init(&m, 2, 20);
    CHECK(run(&fx, &m, &r) == FF802_MIXER_NO_PORT);
    CHECK(m.n_open == 1 && m.n_close == 1 && m.n_connect == 0 && m.n_sent == 0);
    CHECK(strstr(r.detail, "MIDI port of card 1 not available") != NULL);

    /* client without port 1 */
    fake_midi_init(&m, 1, 20);
    m.nports = 3;
    CHECK(run(&fx, &m, &r) == FF802_MIXER_NO_PORT && m.n_sent == 0);
    fx_done(&fx);
}

static void test_refused(void)
{
    fixture fx; fake_midi m; ff802_mixer_result r;
    fx_init(&fx); fx_ff802_cc(&fx, 19); card1(&fx);

    /* name does not match the index */
    fake_midi_init(&m, 1, 20);
    snprintf(m.ports[3].name, sizeof m.ports[3].name, "Something else");
    CHECK(run(&fx, &m, &r) == FF802_MIXER_REFUSED);
    CHECK(m.n_connect == 0 && m.n_sent == 0 && m.n_close == 1);

    /* two kernel clients of the card */
    fake_midi_init(&m, 1, 20);
    m.ports[5] = (ff802_seq_port){ 21, 1, 1, 1, 1, "x Port 2" };
    m.nports = 6;
    CHECK(run(&fx, &m, &r) == FF802_MIXER_REFUSED && m.n_sent == 0);

    /* two cards on the connection */
    mkdirs(&fx, "bus/usb/devices/" PORT "/" PORT ":1.1/sound/card2/midiC2D0");
    fake_midi_init(&m, 1, 20);
    CHECK(run(&fx, &m, &r) == FF802_MIXER_REFUSED && m.n_open == 0);
    fx_done(&fx);
}

/* the connection changes between finding the port and connecting */
static int g_change;
static int list_then_change(void *self, ff802_seq_port *out, size_t max, size_t *n)
{
    int rc = fm_list(self, out, max, n);
    if (g_change == 1)
        fx_ff802_cc(g_fx, 20);                          /* reconnected */
    else if (g_change == 2)
        fx_ff802_prop(g_fx, 19);                        /* back in proprietary mode */
    else if (g_change == 3)
        fx_unplug(g_fx, PORT);
    return rc;
}
static int open_hooked(void *ctx, ff802_midi_backend *be)
{
    int rc = fm_open(ctx, be);
    be->list_ports = list_then_change;
    return rc;
}

static void test_connection_changed(void)
{
    for (g_change = 1; g_change <= 3; g_change++) {
        fixture fx; fake_midi m; ff802_mixer_result r;
        fx_init(&fx); fx_ff802_cc(&fx, 19); card1(&fx);
        g_fx = &fx;
        fake_midi_init(&m, 1, 20);
        ff802_sysfs_dev d = snapshot(&fx);
        ff802_midi_factory f = fake_midi_factory(&m);
        f.open = open_hooked;
        ff802_mixer_options o = fast();
        CHECK(ff802_mixer_run(fx.paths.sysfs_root, &d, &f, &o, NULL, &r) == FF802_MIXER_REFUSED);
        CHECK(m.n_connect == 0 && m.n_sent == 0 && m.n_close == 1);
        CHECK(strstr(r.detail, "nothing sent") != NULL);
        fx_done(&fx);
    }
}

static void test_errors(void)
{
    fixture fx; fake_midi m; ff802_mixer_result r;
    fx_init(&fx); fx_ff802_cc(&fx, 19); card1(&fx);

    fake_midi_init(&m, 1, 20);
    m.open_err = -ENOENT;
    CHECK(run(&fx, &m, &r) == FF802_MIXER_NOT_SENT && m.n_close == 0);
    CHECK(strstr(r.detail, "cannot open the ALSA sequencer") != NULL);

    fake_midi_init(&m, 1, 20);
    m.list_err = -EIO;
    CHECK(run(&fx, &m, &r) == FF802_MIXER_NOT_SENT && m.n_close == 1);

    fake_midi_init(&m, 1, 20);
    m.connect_err = -EBUSY;
    CHECK(run(&fx, &m, &r) == FF802_MIXER_NOT_SENT);
    CHECK(m.n_sent == 0 && m.n_close == 1);
    CHECK(strstr(r.detail, "cannot connect to MIDI port 20:1") != NULL);

    /* sending fails at message 7: stop, 6 written, no retry */
    fake_midi_init(&m, 1, 20);
    m.send_err_at = 7;
    CHECK(run(&fx, &m, &r) == FF802_MIXER_INCOMPLETE);
    CHECK(r.written == 6 && m.n_sent == 6 && m.n_send_calls == 7 && m.n_close == 1);
    CHECK(strstr(r.detail, "register 7 of 204 (0x4124)") != NULL);
    CHECK(strstr(r.detail, "6 written, nothing retried") != NULL);

    /* fails at the first Input 9 message: the whole v2 part (26) is written */
    fake_midi_init(&m, 1, 20);
    m.send_err_at = 27;
    CHECK(run(&fx, &m, &r) == FF802_MIXER_INCOMPLETE);
    CHECK(r.written == 26 && m.n_sent == 26 && m.n_send_calls == 27);
    CHECK(strstr(r.detail, "register 27 of 204 (0x4008)") != NULL);
    CHECK(strstr(r.detail, "26 written, nothing retried") != NULL);

    /* fails at the last v3 message: 37 written, no retry */
    fake_midi_init(&m, 1, 20);
    m.send_err_at = 38;
    CHECK(run(&fx, &m, &r) == FF802_MIXER_INCOMPLETE);
    CHECK(r.written == 37 && m.n_send_calls == 38);
    CHECK(strstr(r.detail, "register 38 of 204 (0x42C8)") != NULL);

    /* fails at the first new v4 message: the whole v3 part (38) is written */
    fake_midi_init(&m, 1, 20);
    m.send_err_at = 39;
    CHECK(run(&fx, &m, &r) == FF802_MIXER_INCOMPLETE);
    CHECK(r.written == 38 && m.n_send_calls == 39);
    CHECK(strstr(r.detail, "register 39 of 204 (0x4021)") != NULL);

    /* fails at the last v4 message: 167 written */
    fake_midi_init(&m, 1, 20);
    m.send_err_at = 168;
    CHECK(run(&fx, &m, &r) == FF802_MIXER_INCOMPLETE);
    CHECK(r.written == 167 && m.n_send_calls == 168);
    CHECK(strstr(r.detail, "register 168 of 204 (0x42EA)") != NULL);

    /* fails at the first new v5 message: the whole v4 part (168) is written */
    fake_midi_init(&m, 1, 20);
    m.send_err_at = 169;
    CHECK(run(&fx, &m, &r) == FF802_MIXER_INCOMPLETE);
    CHECK(r.written == 168 && m.n_send_calls == 169);
    CHECK(strstr(r.detail, "register 169 of 204 (0x4009)") != NULL);

    /* fails at the very last message (Input 12 -> Phones 12): 203 written */
    fake_midi_init(&m, 1, 20);
    m.send_err_at = 204;
    CHECK(run(&fx, &m, &r) == FF802_MIXER_INCOMPLETE);
    CHECK(r.written == 203 && m.n_send_calls == 204);
    CHECK(strstr(r.detail, "register 204 of 204 (0x42CB)") != NULL);

    /* the first message fails */
    fake_midi_init(&m, 1, 20);
    m.send_err_at = 1;
    CHECK(run(&fx, &m, &r) == FF802_MIXER_INCOMPLETE && r.written == 0 && m.n_send_calls == 1);
    fx_done(&fx);
}

static void test_disabled_and_unavailable(void)
{
    fixture fx; fake_midi m; ff802_mixer_result r;
    fx_init(&fx); fx_ff802_cc(&fx, 19); card1(&fx);

    /* writes not compiled in: port is found and reported, nothing else */
    fake_midi_init(&m, 1, 20);
    m.write_enabled = 0;
    CHECK(run(&fx, &m, &r) == FF802_MIXER_DISABLED_BUILD);
    CHECK(m.n_list == 1 && m.n_connect == 0 && m.n_send_calls == 0 && m.n_close == 1);
    CHECK(r.client == 20 && r.port == 1);
    CHECK(strstr(r.detail, "not compiled into this build") != NULL);

    /* no backend */
    ff802_sysfs_dev d = snapshot(&fx);
    CHECK(ff802_mixer_run(fx.paths.sysfs_root, &d, NULL, NULL, NULL, &r) == FF802_MIXER_UNAVAILABLE);
    CHECK(ff802_mixer_run(fx.paths.sysfs_root, NULL, NULL, NULL, NULL, &r) == FF802_MIXER_REFUSED);
    CHECK(ff802_mixer_run(fx.paths.sysfs_root, &d, NULL, NULL, NULL, NULL) == FF802_MIXER_REFUSED);
    fx_done(&fx);
}

static void test_strings(void)
{
    static const char *const W[] = { "off", "done", "disabled-build", "unavailable",
                                     "no-port", "refused", "not-sent", "incomplete",
                                     "dry-run", "aborted" };
    for (int i = 0; i <= (int)FF802_MIXER_ABORTED; i++) {
        CHECK(strcmp(ff802_mixer_outcome_str((ff802_mixer_outcome)i), W[i]) == 0);
        CHECK(ff802_mixer_outcome_failed((ff802_mixer_outcome)i) == (i >= 2 && i <= 7));
    }
    ff802_mixer_options o;
    ff802_mixer_default_options(&o);
    CHECK(o.timeout_ms == 15000 && o.poll_ms == 100 && o.gap_ms == 10 && o.settle_ms == 200);
    CHECK(o.dry_run == 0 && o.confirm == NULL && o.confirm_user == NULL);
}

/* Dry run, confirmation and the pause before closing. */
static int g_confirm_calls;
static int confirm_no(void *u, const ff802_mixer_result *r)
{
    (void)u;
    g_confirm_calls++;
    return r->client == 20 && r->port == 1 ? 0 : 1;
}
static int confirm_yes(void *u, const ff802_mixer_result *r)
{
    fake_midi *m = u;
    g_confirm_calls++;
    /* nothing has been sent or connected when asked */
    return m->n_connect == 0 && m->n_send_calls == 0 && r->written == 0;
}

static void test_dry_run_confirm_settle(void)
{
    fixture fx; fake_midi m; ff802_mixer_result r;
    fx_init(&fx); fx_ff802_cc(&fx, 19); card1(&fx);
    ff802_sysfs_dev d = snapshot(&fx);

    /* dry run: port found and reported, no connect, works without writes */
    fake_midi_init(&m, 1, 20);
    m.write_enabled = 0;
    ff802_midi_factory f = fake_midi_factory(&m);
    ff802_mixer_options o = fast();
    o.dry_run = 1;
    CHECK(ff802_mixer_run(fx.paths.sysfs_root, &d, &f, &o, NULL, &r) == FF802_MIXER_DRY_RUN);
    CHECK(r.client == 20 && r.port == 1 && m.n_connect == 0 && m.n_send_calls == 0 && m.n_close == 1);
    CHECK(!ff802_mixer_outcome_failed(r.outcome));

    /* confirmation declined: nothing sent */
    fake_midi_init(&m, 1, 20);
    f = fake_midi_factory(&m);
    o = fast();
    o.confirm = confirm_no;
    g_confirm_calls = 0;
    CHECK(ff802_mixer_run(fx.paths.sysfs_root, &d, &f, &o, NULL, &r) == FF802_MIXER_ABORTED);
    CHECK(g_confirm_calls == 1 && m.n_connect == 0 && m.n_send_calls == 0 && m.n_close == 1);

    /* confirmation given before anything is sent; then 204 + settle */
    fake_midi_init(&m, 1, 20);
    f = fake_midi_factory(&m);
    o = fast();
    o.confirm = confirm_yes;
    o.confirm_user = &m;
    o.gap_ms = 10;
    o.settle_ms = 200;
    g_confirm_calls = 0;
    CHECK(ff802_mixer_run(fx.paths.sysfs_root, &d, &f, &o, NULL, &r) == FF802_MIXER_DONE);
    CHECK(g_confirm_calls == 1 && m.n_sent == 204 && m.n_close == 1);
    CHECK(m.n_sleep == 204 && m.slept_ms == 203u * 10u + 200u);

    /* a build without writes is refused before asking */
    fake_midi_init(&m, 1, 20);
    m.write_enabled = 0;
    f = fake_midi_factory(&m);
    o = fast();
    o.confirm = confirm_yes;
    o.confirm_user = &m;
    g_confirm_calls = 0;
    CHECK(ff802_mixer_run(fx.paths.sysfs_root, &d, &f, &o, NULL, &r) == FF802_MIXER_DISABLED_BUILD);
    CHECK(g_confirm_calls == 0);
    fx_done(&fx);
}

static void test_messages(void)
{
    const ff802_mixer_entry *t = ff802_mixer_init_table();
    for (unsigned i = 0; i < 204u; i++) {
        uint8_t a[12], b[12];
        CHECK(ff802_mixer_init_message(i, a) == FF802_OK);
        CHECK(ff802_rme_sysex_reg(t[i].addr, t[i].value, b) == FF802_OK);
        CHECK_BYTES(a, b, 12);
    }
    uint8_t c[12];
    CHECK(ff802_mixer_init_message(204, c) == FF802_ERR_ADDR_RANGE);
}


/* passes = 2 (the service): the same 204 messages again after repeat_ms */
static fixture *g_fx2;
static void reconnect_in_pause(fake_midi *m)
{
    if (m->n_sleep == 204)          /* 203 gaps, then the pause before pass 2 */
        fx_ff802_cc(g_fx2, 20);
}

static ff802_mixer_outcome run2(fixture *fx, fake_midi *m, ff802_mixer_result *r)
{
    ff802_sysfs_dev d = snapshot(fx);
    ff802_midi_factory f = fake_midi_factory(m);
    ff802_mixer_options o = fast();
    o.passes = 2;
    o.repeat_ms = 500;
    return ff802_mixer_run(fx->paths.sysfs_root, &d, &f, &o, NULL, r);
}

static void test_two_passes(void)
{
    fixture fx; fake_midi m; ff802_mixer_result r;
    fx_init(&fx); fx_ff802_cc(&fx, 19); card1(&fx);

    fake_midi_init(&m, 1, 20);
    CHECK(run2(&fx, &m, &r) == FF802_MIXER_DONE);
    CHECK(m.n_sent == 408 && m.n_connect == 1 && m.n_close == 1);
    for (unsigned i = 0; i < 204u; i++)
        CHECK_BYTES(m.sent[i], m.sent[204u + i], FF802_MIXER_SYSEX_SIZE);
    CHECK(r.written == 204 && r.passes_done == 2);
    CHECK(m.slept_ms == 203 + 500 + 203);
    CHECK(strstr(r.detail, "204 registers sent to MIDI port 20:1") != NULL &&
          strstr(r.detail, "twice") != NULL);

    /* the default (manual run) is one pass */
    fake_midi_init(&m, 1, 20);
    CHECK(run(&fx, &m, &r) == FF802_MIXER_DONE && m.n_sent == 204 && r.passes_done == 1);
    ff802_mixer_options d;
    ff802_mixer_default_options(&d);
    CHECK(d.passes == 1 && d.repeat_ms == FF802_MIXER_REPEAT_MS && FF802_MIXER_REPEAT_MS == 5000u);

    /* pass 2 fails at its 7th message: incomplete, pass 1 complete, no retry */
    fake_midi_init(&m, 1, 20);
    m.send_err_at = 211;
    CHECK(run2(&fx, &m, &r) == FF802_MIXER_INCOMPLETE);
    CHECK(r.written == 204 && r.passes_done == 1 && m.n_send_calls == 211 && m.n_close == 1);
    CHECK(strstr(r.detail, "pass 2: sending register 7 of 204 (0x4124) failed") != NULL);
    CHECK(strstr(r.detail, "pass 1 complete, nothing retried") != NULL);
    CHECK(ff802_mixer_outcome_failed(r.outcome));

    /* pass 2 fails at its last message (Input 12 -> Phones 12): incomplete */
    fake_midi_init(&m, 1, 20);
    m.send_err_at = 408;
    CHECK(run2(&fx, &m, &r) == FF802_MIXER_INCOMPLETE);
    CHECK(r.written == 204 && r.passes_done == 1 && m.n_send_calls == 408 && m.n_sent == 407);
    CHECK(strstr(r.detail, "pass 2: sending register 204 of 204 (0x42CB) failed") != NULL);

    /* the unit reconnects during the pause: pass 2 skipped, pass 1 counts */
    fake_midi_init(&m, 1, 20);
    g_fx2 = &fx;
    m.on_sleep = reconnect_in_pause;
    CHECK(run2(&fx, &m, &r) == FF802_MIXER_DONE);
    CHECK(m.n_sent == 204 && r.passes_done == 1);
    CHECK(strstr(r.detail, "pass 2 skipped") != NULL);
    fx_done(&fx);
}
/* A caller's list (ff802-input): exactly these entries, only allowed input
 * stage writes (Inst 9..12, 0/1); 48 V or any mixer register is refused
 * before the sequencer is opened. */
static void test_caller_list(void)
{
    fixture fx; fake_midi m; ff802_mixer_result r;
    fx_init(&fx); fx_ff802_cc(&fx, 19); card1(&fx);
    ff802_sysfs_dev d = snapshot(&fx);
    ff802_mixer_entry e;
    CHECK(ff802_input_inst_entry(10, 1, &e) == 0);

    fake_midi_init(&m, 1, 20);
    ff802_midi_factory f = fake_midi_factory(&m);
    ff802_mixer_options o = fast();
    o.list = &e;
    o.count = 1;
    CHECK(ff802_mixer_run(fx.paths.sysfs_root, &d, &f, &o, NULL, &r) == FF802_MIXER_DONE);
    CHECK(m.n_sent == 1 && r.written == 1 && m.n_connect == 1 && m.n_close == 1);
    const uint8_t want[12] = { 0xF0, 0x00, 0x20, 0x0D, 0x10, 0x00, 0x01, 0x00, 0x24, 0x48, 0x00, 0xF7 };
    CHECK_BYTES(m.sent[0], want, 12);
    CHECK(strstr(r.detail, "1 registers sent to MIDI port 20:1") != NULL);

    /* 48 V of input 10 (0x0908) and a matrix register: refused, nothing opened */
    const ff802_mixer_entry bad[] = {
        { 0x0908, 1, 0, FF802_MIXER_INPUT_INST, 10 },
        { 0x0909, 2, 0, FF802_MIXER_INPUT_INST, 10 },
        { 0x4009, 0x2666, 1, FF802_MIXER_INPUT_ROUTE, 10 },
    };
    for (unsigned b = 0; b < 3u; b++) {
        fake_midi_init(&m, 1, 20);
        f = fake_midi_factory(&m);
        o.list = &bad[b];
        o.count = 1;
        CHECK(ff802_mixer_run(fx.paths.sysfs_root, &d, &f, &o, NULL, &r) == FF802_MIXER_REFUSED);
        CHECK(m.n_open == 0 && m.n_sent == 0);
        CHECK(strstr(r.detail, "not an allowed caller write") != NULL);
    }
    /* an allowed write followed by a forbidden one: the whole list is refused */
    const ff802_mixer_entry mixed[] = { e, bad[0] };
    fake_midi_init(&m, 1, 20);
    f = fake_midi_factory(&m);
    o.list = mixed;
    o.count = 2;
    CHECK(ff802_mixer_run(fx.paths.sysfs_root, &d, &f, &o, NULL, &r) == FF802_MIXER_REFUSED);
    CHECK(m.n_open == 0 && m.n_sent == 0);
    /* the v5 rollback list: allowed, exactly its 36 values once (one pass) */
    fake_midi_init(&m, 1, 20);
    f = fake_midi_factory(&m);
    o.list = ff802_mixer_rollback_v5_table();
    o.count = FF802_MIXER_ROLLBACK_V5_COUNT;
    o.passes = 1;
    CHECK(ff802_mixer_run(fx.paths.sysfs_root, &d, &f, &o, NULL, &r) == FF802_MIXER_DONE);
    CHECK(m.n_sent == 36 && r.written == 36 && m.n_connect == 1);
    for (unsigned i = 0; i < 36u; i++) {
        uint8_t off[FF802_MIXER_SYSEX_SIZE];
        CHECK(ff802_rme_sysex_reg(ff802_mixer_init_table()[168u + i].addr, 0x0000, off) == FF802_OK);
        CHECK_BYTES(m.sent[i], off, FF802_MIXER_SYSEX_SIZE);
    }
    /* a rollback address with another value, or Input 9 off: refused */
    const ff802_mixer_entry bad2[] = {
        { 0x4009, 0x2666, 1, FF802_MIXER_INPUT_OFF, 10 },
        { 0x4008, 0x0000, 1, FF802_MIXER_INPUT_OFF, 9 },
    };
    for (unsigned b = 0; b < 2u; b++) {
        fake_midi_init(&m, 1, 20);
        f = fake_midi_factory(&m);
        o.list = &bad2[b];
        o.count = 1;
        CHECK(ff802_mixer_run(fx.paths.sysfs_root, &d, &f, &o, NULL, &r) == FF802_MIXER_REFUSED);
        CHECK(m.n_open == 0 && m.n_sent == 0);
    }
    /* empty list: refused */
    o.list = &e;
    o.count = 0;
    CHECK(ff802_mixer_run(fx.paths.sysfs_root, &d, &f, &o, NULL, &r) == FF802_MIXER_REFUSED);
}

int main(void)
{
    test_dry_run_confirm_settle();
    test_messages();
    test_done();
    test_waits();
    test_no_port();
    test_refused();
    test_connection_changed();
    test_errors();
    test_disabled_and_unavailable();
    test_strings();
    test_two_passes();
    test_caller_list();
    TEST_EXIT();
}
