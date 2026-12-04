#!/bin/sh
# Input stage tool (ff802-input), without hardware:
#  - the simulation build (simulated MIDI backend, fake sysfs below a
#    private root): --list, dry run, --apply sends exactly one Inst write
#    (bytes computed independently below), no confirmation, refused options
#    (48 V, gain), unit selection, failures;
#  - the real program: only --help, --version, --list and usage errors
#    (nothing that reaches sysfs or ALSA), and its symbols with nm.
#
# Usage: test_input_tool.sh <source dir> <sim program> <real program or -> <nm> <scratch dir>

set -u
LC_ALL=C
export LC_ALL

SRC=$1
SIM=$2
REAL=$3
NM=$4
T=$5
fails=0
checks=0

ok() {
    checks=$((checks + 1))
    if eval "$2"; then
        echo "ok   $1"
    else
        echo "FAIL $1"
        fails=$((fails + 1))
    fi
}

case $T in
    */in-scratch) ;;
    *) echo "refusing unexpected scratch dir: $T" >&2; exit 2 ;;
esac
rm -rf -- "${T:?}"
mkdir -p "$T"
R=$T/root
PORT=3-2.4.1.1.3
DEVS=$R/sys/bus/usb/devices
MIDI=$R/midi.log
unset FF802_SIM_SEQ_OPEN_ERR FF802_SIM_SEQ_LIST_ERR FF802_SIM_SEQ_CONNECT_ERR \
      FF802_SIM_SEQ_SEND_ERR_AT FF802_SIM_MIXER_WRITE FF802_SIM_MIXER_TIMEOUT_MS \
      FF802_SIM_SEQ_PORTS_AFTER

# RME SysEx of one register write, computed here (odd parity in bit 31,
# 5 x 7 bits LSB first) independently of the C codec.
enc() {
    awk -v a="$(($1))" -v v="$(($2))" 'BEGIN { w = a * 65536 + v; n = 0; x = w
        while (x > 0) { n += x % 2; x = int(x / 2) }
        if (n % 2 == 0) w += 2147483648
        s = "F0 00 20 0D 10 00"
        for (i = 0; i < 5; i++) s = s sprintf(" %02X", int(w / (2 ^ (7 * i))) % 128)
        print s " F7" }'
}
ok "independent encoder reproduces the tested CC disable command and a v4 entry" \
    '[ "$(enc 0x3D44 0xFFFE)" = "F0 00 20 0D 10 00 7E 7F 13 6A 0B F7" ] &&
     [ "$(enc 0x42A2 0)" = "F0 00 20 0D 10 00 00 00 08 15 04 F7" ]'

dev() { # dev <name> <vid> <pid> <devnum>
    d=$DEVS/$1; mkdir -p "$d"
    echo "$2" > "$d/idVendor"; echo "$3" > "$d/idProduct"; echo 3 > "$d/busnum"
    echo "$4" > "$d/devnum"; echo 480 > "$d/speed"; echo RME > "$d/manufacturer"
    echo "Fireface 802 (24047128)" > "$d/product"
}
card() { mkdir -p "$DEVS/$1/$1:1.0/sound/card$2/midiC$2D0"; }
seqports() {
    cat > "$R/seq-ports" <<EOF
0 0 kernel -1 - Timer
$1 0 kernel 1 w Fireface 802 (24047128) Port 1
$1 1 kernel 1 w Fireface 802 (24047128) Port 2
144 0 user -1 w input
EOF
}
reset() {
    rm -rf -- "${R:?}"
    mkdir -p "$DEVS"
    dev "$PORT" 0424 3fdd 53; card "$PORT" 1; seqports 20
}
run() { # run <stdin text> <args...>: print the exit code
    input=$1; shift
    printf '%s\n' "$input" | env FF802_AUTO_ROOT="$R" "$SIM" "$@" > "$T/out.txt" 2>&1
    echo $?
}
sysex() { n=$(grep -c '^sysex F0' "$MIDI" 2>/dev/null); echo "${n:-0}"; }
connects() { n=$(grep -c '^seq connect' "$MIDI" 2>/dev/null); echo "${n:-0}"; }
sent_list() { grep '^sysex F0' "$MIDI" | sed 's/^sysex //'; }

# --- list and help -------------------------------------------------------------------
reset
rc=$(run "" --list)
ok "--list: Inst and 48 V registers of 9..12, gain front knob only, no device access" \
    '[ "$rc" = 0 ] && [ ! -e "$MIDI" ] &&
     grep -Eq "^ +9 +0x0809 \(0/1\) +0x0808 \(never\) +front knob only$" "$T/out.txt" &&
     grep -Eq "^ +10 +0x0909 \(0/1\) +0x0908 \(never\) +front knob only$" "$T/out.txt" &&
     grep -Eq "^ +11 +0x0A09 \(0/1\) +0x0A08 \(never\) +front knob only$" "$T/out.txt" &&
     grep -Eq "^ +12 +0x0B09 \(0/1\) +0x0B08 \(never\) +front knob only$" "$T/out.txt" &&
     grep -q "not yet" "$T/out.txt" && grep -q "ff802-mixer-init-v5" "$T/out.txt"'
rc=$(run "" --help)
ok "--help: names Inst, refuses 48 V and gain" \
    '[ "$rc" = 0 ] && grep -q -- "--inst N on" "$T/out.txt" && grep -q "48 V phantom power (never" "$T/out.txt"'

# --- refused and wrong arguments --------------------------------------------------------
for a in "" "--inst" "--inst 10" "--inst 8 on" "--inst 13 on" "--inst 0x09 on" "--inst 10 yes" \
         "--inst 10 1" "--list --inst 10 on" "--list --apply" "--inst 10 on --inst 11 on" \
         "--apply" "--inst 10 on extra" "--48v" "--phantom" "--gain" "--inst 10 on --48v" \
         "--inst 10 on --gain 20"; do
    reset
    # shellcheck disable=SC2086
    rc=$(run SEND $a)
    ok "arguments '$a': usage error, nothing opened or sent" '[ "$rc" = 2 ] && [ ! -e "$MIDI" ]'
done
reset
rc=$(run "" --48v)
ok "--48v: explicitly refused (never phantom power)" 'grep -q "never switches 48 V" "$T/out.txt"'
rc=$(run "" --gain)
ok "--gain: explained (front knobs, no register)" 'grep -q "front knobs" "$T/out.txt"'

# --- dry run ------------------------------------------------------------------------------
reset
rc=$(run "" --inst 10 on)
ok "--inst 10 on without --apply: dry run, port found, nothing connected or sent" \
    '[ "$rc" = 0 ] && grep -q "^ff802-input .*: dry run" "$T/out.txt" &&
     grep -Fq "0x0909 = 0x0001  Input 10 Inst (TS jack), on" "$T/out.txt" &&
     grep -q "$(enc 0x0909 1)" "$T/out.txt" &&
     grep -q "^mixer: 1 register write(s) given by the caller." "$T/out.txt" &&
     grep -q "^mixer: MIDI port 20:1 .Fireface 802 (24047128) Port 2. of card 1" "$T/out.txt" &&
     grep -q "^result: dry-run" "$T/out.txt" && [ "$(connects)" = 0 ] && [ "$(sysex)" = 0 ]'
reset
rc=$(FF802_SIM_MIXER_WRITE=0 run "" --inst 9 off)
ok "dry run also works in a build without writes" '[ "$rc" = 0 ] && grep -q "NOT compiled in" "$T/out.txt"'

# --- apply: every input, on and off --------------------------------------------------
for i in 9 10 11 12; do
    a=$(printf '0x%02X09' $((i - 1)))
    for v in on off; do
        if [ "$v" = on ]; then n=1; else n=0; fi
        reset
        rc=$(run SEND --inst "$i" "$v" --apply)
        ok "--inst $i $v --apply: one connection, exactly $a = $n, then close" \
            '[ "$rc" = 0 ] && [ "$(connects)" = 1 ] && grep -qx "seq connect 20:1" "$MIDI" &&
             [ "$(sysex)" = 1 ] && [ "$(sent_list)" = "$(enc "$a" "$n")" ] &&
             [ "$(tail -n 1 "$MIDI")" = "seq close" ] &&
             grep -q "^mixer: set $a = 0x000$n (Input $i Inst (TS jack), $v) \[1/1\]$" "$T/out.txt" &&
             grep -q "^result: done: 1 registers sent" "$T/out.txt" &&
             grep -q "check the TS LED of input $i" "$T/out.txt"'
    done
done
ok "nothing but the Inst register was ever sent (no ..08 = 48 V, no mixer table)" \
    '! grep -q "^mixer: set 0x0.08\|configuration ff802-mixer-init" "$T/out.txt"'

# no interactive confirmation (since 0.6.0): --apply alone authorises it
for answer in "" "no" "abort"; do
    reset
    rc=$(run "$answer" --inst 10 on --apply)
    ok "--apply without a terminal, stdin '$answer': no prompt, the one write, exit 0" \
        '[ "$rc" = 0 ] && [ "$(connects)" = 1 ] && [ "$(sysex)" = 1 ] && [ "$(sent_list)" = "$(enc 0x0909 1)" ] &&
         ! grep -qi "type SEND\|interactive terminal\|anything else aborts" "$T/out.txt" &&
         grep -q "^Switching Inst of input 10 ON (register 0x0909 = 1)" "$T/out.txt"'
done
reset
rc=$(env FF802_AUTO_ROOT="$R" "$SIM" --inst 12 off --apply < /dev/null > "$T/out.txt" 2>&1; echo $?)
ok "--apply with stdin /dev/null: sent, exit 0" '[ "$rc" = 0 ] && [ "$(sysex)" = 1 ] && [ "$(sent_list)" = "$(enc 0x0B09 0)" ]'
reset
rc=$(run "" --inst 10 on)
ok "without --apply still only a dry run (nothing connected or sent), also without a terminal" \
    '[ "$rc" = 0 ] && [ "$(connects)" = 0 ] && [ "$(sysex)" = 0 ] && grep -q "^result: dry-run" "$T/out.txt"'
reset
rc=$(FF802_SIM_MIXER_WRITE=0 run SEND --inst 10 on --apply)
ok "--apply in a build without writes: refused, nothing connected" \
    '[ "$rc" = 3 ] && [ "$(connects)" = 0 ] && ! grep -q "Type SEND" "$T/out.txt" &&
     grep -q "^result: disabled-build" "$T/out.txt"'

# --- failures and unit selection ----------------------------------------------------
reset
rc=$(FF802_SIM_SEQ_SEND_ERR_AT=1 run SEND --inst 10 on --apply)
ok "sending fails: exit 4, nothing retried" \
    '[ "$rc" = 4 ] && [ "$(sysex)" = 0 ] && [ "$(grep -c "^sysex FAILED" "$MIDI")" = 1 ] &&
     grep -q "^result: incomplete" "$T/out.txt"'
reset; rm -rf -- "${DEVS:?}/$PORT"
rc=$(run SEND --inst 10 on --apply)
ok "no Fireface 802: refused, nothing opened" '[ "$rc" = 3 ] && [ ! -e "$MIDI" ]'
reset; dev "$PORT" 2a39 3fcd 53
rc=$(run SEND --inst 10 on --apply)
ok "unit in proprietary mode: refused, nothing opened" '[ "$rc" = 3 ] && [ ! -e "$MIDI" ]'
reset; dev 3-2.4.1.1.4 0424 3fdd 54; card 3-2.4.1.1.4 2
rc=$(run SEND --inst 10 on --apply)
ok "two units in CC mode: refused, never chosen silently" '[ "$rc" = 3 ] && [ ! -e "$MIDI" ]'
rc=$(run SEND --inst 10 on --apply --connection "$PORT")
ok "two units, one named: only that one" '[ "$rc" = 0 ] && [ "$(sysex)" = 1 ] && grep -q "of card 1 for $PORT" "$T/out.txt"'
reset; rm -f -- "$R/seq-ports"
rc=$(FF802_SIM_MIXER_TIMEOUT_MS=200 run SEND --inst 10 on --apply)
ok "no MIDI port: exit 3, nothing sent" '[ "$rc" = 3 ] && [ "$(sysex)" = 0 ] && grep -q "^result: no-port" "$T/out.txt"'

env -u FF802_AUTO_ROOT "$SIM" --inst 10 on > /dev/null 2>&1; rc=$?
ok "simulation refuses to run without its private root" '[ "$rc" = 2 ]'
ok "simulation build links neither libasound nor libusb" \
    '! "$NM" -D --undefined-only "$SIM" | grep -Eq " (snd_|libusb_)"'
ok "source: no register address literal in the tool (only from input_ctl.h)" \
    '! grep -Eq "0x[0-9A-Fa-f]{4}u|0x0[89A-B]0[89]" "$SRC/tools/ff802_input.c"'

# --- the real program ---------------------------------------------------------------------
if [ "$REAL" != "-" ]; then
    "$REAL" --version > "$T/rv.txt" 2>&1; rc1=$?
    "$REAL" --help > /dev/null 2>&1; rc2=$?
    "$REAL" --list > "$T/rl.txt" 2>&1; rc3=$?
    "$REAL" --apply > /dev/null 2>&1; rc4=$?
    "$REAL" --48v > /dev/null 2>&1; rc5=$?
    ok "real program: --version/--help/--list, usage errors; --list without device access" \
        '[ "$rc1" = 0 ] && [ "$rc2" = 0 ] && [ "$rc3" = 0 ] && [ "$rc4" = 2 ] && [ "$rc5" = 2 ] &&
         grep -Eq "^ +10 +0x0909 \(0/1\) +0x0908 \(never\)" "$T/rl.txt"'
    und=$("$NM" -D --undefined-only "$REAL" | awk '{ print $2 }' | sed 's/@.*//')
    has() { printf '%s\n' "$und" | grep -qx "$1"; }
    none_of() { for s in "$@"; do has "$s" && return 1; done; return 0; }
    ok "real program: ALSA sequencer only (no rawmidi, control, PCM, libusb)" \
        'has snd_seq_open && none_of snd_rawmidi_open snd_ctl_open snd_ctl_elem_write snd_pcm_open libusb_init libusb_open'
    if grep -q "register writes enabled" "$T/rv.txt"; then
        ok "real program (writes enabled): subscribe and direct output linked" \
            'has snd_seq_connect_to && has snd_seq_event_output_direct'
    else
        ok "real program (writes disabled): no subscribe or output function linked" \
            'none_of snd_seq_connect_to snd_seq_create_simple_port snd_seq_event_output_direct'
    fi
else
    echo "skip real program checks (no alsa-lib)"
fi

echo "$checks checks, $fails failures"
[ "$fails" -eq 0 ]
