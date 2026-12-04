#!/bin/sh
# ff802-inputs-check.sh: read-only checks for the hardware test of the
# front inputs 9..12 (mixer initialisation ff802-mixer-init-v5, 204
# registers; ff802-input; UCM profile 0.4.0). See docs/audio_inputs.md.
#
#   tools/hw-test/ff802-inputs-check.sh pre <new dir> <rollback dir>
#        before the installation: the new packages and the packages for
#        the way back, each directory with its SHA256SUMS
#   tools/hw-test/ff802-inputs-check.sh post <since>
#        after a power cycle or reconnect: journal of the mixer
#        initialisation, mixer-result; <since> as for journalctl
#        (e.g. "10 min ago")
#   tools/hw-test/ff802-inputs-check.sh udev
#        if a connection was not initialised: udev properties of the
#        Fireface (SYSTEMD_WANTS, TAGS), the installed rule, the units of
#        this boot and the udev/systemd journal (read only)
#
# Reads only: package files, dpkg status, the journal (journalctl -t
# ff802-cc-auto -o cat), /run/ff802-cc-auto, /var/lib/ff802-cc-auto and
# sysfs. Sends nothing, installs nothing, needs no root.
# Test overrides: FF802_CHECK_JOURNAL (file instead of journalctl),
# FF802_CHECK_ROOT (prefix for /run, /var/lib, /sys), FF802_CHECK_REPEAT_MS
# (pause before pass 2, default 5000).

set -u
LC_ALL=C
export LC_ALL

ROOT=${FF802_CHECK_ROOT:-}
RUN=$ROOT/run/ff802-cc-auto
STATE=$ROOT/var/lib/ff802-cc-auto
REPEAT=${FF802_CHECK_REPEAT_MS:-5000}
fails=0

ok() { if eval "$2"; then echo "ok   $1"; else echo "FAIL $1"; fails=$((fails + 1)); fi; }
info() { echo "info $*"; }

sums_ok() { # sums_ok <dir> <what>
    d=$1
    ok "$2: SHA256SUMS in $d matches every listed package" \
        '[ -s "$d/SHA256SUMS" ] && (cd "$d" && sha256sum --quiet -c SHA256SUMS)'
    for p in $(cd "$d" && ls *.deb 2>/dev/null); do
        ok "$2: $p listed in SHA256SUMS" 'grep -q "  $p\$" "$d/SHA256SUMS"'
    done
}

case ${1:-} in
pre)
    new=${2:?usage: ff802-inputs-check.sh pre <new dir> <rollback dir>}
    back=${3:?usage: ff802-inputs-check.sh pre <new dir> <rollback dir>}
    sums_ok "$new" new
    sums_ok "$back" rollback
    ok "rollback: ff802-cc-auto and ff802-ucm-profile of the released state present" \
        'ls "$back"/ff802-cc-auto_*.deb > /dev/null 2>&1 && ls "$back"/ff802-ucm-profile_*.deb > /dev/null 2>&1'
    info "installed: $(dpkg-query -W -f='${Package} ${Version} ${Status}; ' 'ff802-*' 2>/dev/null || echo none)"
    info "automation: $(cat "$STATE/mode" 2>/dev/null || echo off), mixer init: $(cat "$STATE/mixer-init" 2>/dev/null || echo off)"
    ;;
post)
    since=${2:?usage: ff802-inputs-check.sh post <since>}
    J=$(mktemp)
    if [ -n "${FF802_CHECK_JOURNAL:-}" ]; then
        cp "$FF802_CHECK_JOURNAL" "$J"
    else
        journalctl -t ff802-cc-auto -o cat --no-pager --since "$since" > "$J" 2>/dev/null
    fi
    has() { grep -q -- "$1" "$J"; }
    cnt() { n=$(grep -c -- "$1" "$J"); echo "${n:-0}"; }
    uniq_set() { grep "$1" "$J" | grep -v "pass 2: " | sed "s/ \[.*//" | sort -u | wc -l; }
    info "installed: $(dpkg-query -W -f='${Package} ${Version}; ' 'ff802-*' 2>/dev/null || echo none) journal lines: $(wc -l < "$J")"
    if has "^CC command sent"; then
        ok "switch: CC command sent once, port reset, re-enumerated in CC mode" \
            '[ "$(cnt "^CC command sent: 01 00 44 BD")" = 1 ] && has "^Port reset triggered: " &&
             has "^Re-enumerated in class-compliant mode: .* 0424:3fdd" && has "^Result: switched"'
    else
        info "no CC command in the journal: the unit started in class-compliant mode"
    fi
    ok "mixer: configuration v5 verified (204 entries, 0xCB67AE61)" \
        'has "^mixer: configuration ff802-mixer-init-v5, 204 entries, checksum 0xCB67AE61 (verified)\.$"'
    ok "mixer: entries 1..168 = v4 (0xC43D2879), 1..38 = v3, 1..26 = v2" \
        'has "^mixer: entries 1\.\.168 are ff802-mixer-init-v4, checksum 0xC43D2879 (verified)\.$" &&
         has "^mixer: entries 1\.\.38 are ff802-mixer-init-v3, checksum 0xEC858A44 (verified)\.$" &&
         has "^mixer: entries 1\.\.26 are ff802-mixer-init-v2, checksum 0xC97A359C (verified)\.$"'
    ok "mixer: 204 registers in pass 1, the last one Input 12 -> Phones 12" \
        '[ "$(cnt "^mixer: set 0x.*\[[0-9]*/204\]$")" -ge 204 ] &&
         has "^mixer: set 0x42CB = 0x2666 (Input 12 -> Phones 12, 30 %) \[204/204\]$"'
    for i in 9 10 11 12; do
        ok "mixer: Input $i -> all twelve outputs at 0x2666" \
            '[ "$(uniq_set "^mixer: set 0x4[0-2][0-9A-F][89AB] = 0x2666 (Input $i -> ")" = 12 ]'
    done
    ok "mixer: the 12 x 12 playback matrix unchanged: 12 routings at 0 dB, 132 off" \
        '[ "$(uniq_set "^mixer: set 0x4[0-2][0-9A-F][0-9A-F] = 0x9000 (Playback ")" = 12 ] &&
         [ "$(uniq_set "^mixer: set 0x4[0-2][0-9A-F][0-9A-F] = 0x0000 (Playback .*, off)")" = 132 ]'
    ok "mixer: no input stage register (Inst, 48 V) in the initialisation" \
        '! has "^mixer: .*set 0x0[89AB]0[89] "'
    ok "mixer: pass 2 sent: the same 204 values again" \
        'has "^mixer: pass 1 of 2 complete; pass 2 (the same 204 values) in $REPEAT ms\.$" &&
         has "^mixer: pass 2: set 0x42CB = 0x2666 (Input 12 -> Phones 12, 30 %) \[204/204\]$"'
    ok "mixer: result done (204 of 204, twice), no FAILED line" \
        'has "^mixer: result done (204 of 204 registers): .*, twice$" && ! has "^mixer: \(pass 2: \)\{0,1\}FAILED"'
    m() { sed -n "s/^$1=//p" "$RUN/mixer-result" 2>/dev/null; }
    ok "mixer-result: done, 204/204, v5 0xCB67AE61, base v4 0xC43D2879" \
        '[ "$(m outcome)" = done ] && [ "$(m written)" = 204/204 ] && [ "$(m config)" = ff802-mixer-init-v5 ] &&
         [ "$(m checksum)" = 0xCB67AE61 ] && [ "$(m base)" = ff802-mixer-init-v4 ] && [ "$(m base_checksum)" = 0xC43D2879 ]'
    port=$(m port)
    ok "unit now in class-compliant mode at $port (0424:3fdd)" \
        '[ -n "$port" ] && [ "$(cat "$ROOT/sys/bus/usb/devices/$port/idVendor" 2>/dev/null):$(cat "$ROOT/sys/bus/usb/devices/$port/idProduct" 2>/dev/null)" = 0424:3fdd ]'
    ok "no mixer-failed notification pending" \
        '! grep -q "^kind=mixer-failed" "$RUN/mixer-event" 2>/dev/null || [ "$(sed -n "s/^devnum=//p" "$RUN/mixer-event")" != "$(m devnum)" ]'
    rm -f "$J"
    ;;
udev)
    found=0
    for d in "$ROOT"/sys/bus/usb/devices/*; do
        [ -f "$d/idVendor" ] || continue
        id="$(cat "$d/idVendor"):$(cat "$d/idProduct")"
        case $id in 0424:3fdd|2a39:3fcd) ;; *) continue ;; esac
        found=1
        echo "--- $(basename "$d") $id busnum $(cat "$d/busnum") devnum $(cat "$d/devnum")"
        udevadm info -q property -p "$d" 2>&1 | grep -E "^(ACTION|SYSTEMD_WANTS|TAGS|CURRENT_TAGS|DEVPATH|USEC_INITIALIZED)=" | sed "s/^/  /"
    done
    [ "$found" = 1 ] || echo "no Fireface 802 (0424:3fdd or 2a39:3fcd) in sysfs"
    echo "--- installed rule"
    ls -l /usr/lib/udev/rules.d/70-ff802-cc-auto.rules /etc/udev/rules.d/70-ff802-cc-auto.rules 2>&1 | sed "s/^/  /"
    sha256sum /usr/lib/udev/rules.d/70-ff802-cc-auto.rules 2>&1 | sed "s/^/  /"
    echo "--- units of this boot"
    systemctl list-units --all --no-legend --no-pager 'ff802-cc-auto*' 2>&1 | sed "s/^/  /"
    echo "--- journal (systemd-udevd, ff802-cc-auto units), this boot"
    journalctl -b --no-pager -o short-iso -u systemd-udevd -u 'ff802-cc-auto*' 2>/dev/null | tail -n 40 | sed "s/^/  /"
    exit 0
    ;;
*)
    sed -n '2,24p' "$0" | sed 's/^# \{0,1\}//'
    exit 2
    ;;
esac
[ "$fails" -eq 0 ] && echo "all checks passed" || echo "$fails check(s) FAILED"
[ "$fails" -eq 0 ]
