#!/bin/sh
# ff802-cc enable/disable without interactive confirmation (since 0.6.0),
# simulation build: simulated USB backend (usb.log), fake sysfs/procfs
# below a private root, simulated hub port reset. Every run has stdin
# from /dev/null (no terminal) and must not wait for input. Checks: the
# exact USB calls (one transfer, never repeated), the port reset, and that
# every precondition and the final re-check still stop the write.
#
# Usage: test_cc_tool.sh <source dir> <sim program> <nm> <scratch dir>

set -u
LC_ALL=C
export LC_ALL

SRC=$1
SIM=$2
NM=$3
T=$4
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
    */cc-scratch) ;;
    *) echo "refusing unexpected scratch dir: $T" >&2; exit 2 ;;
esac
rm -rf -- "${T:?}"
mkdir -p "$T"
R=$T/root
PORT=3-2.4.1.1.3
HUB=3-2.4.1.1
DEVS=$R/sys/bus/usb/devices
HUBPORT=$DEVS/$HUB/$HUB:1.0/$HUB-port3
IF3=$DEVS/$PORT:1.3
LOG=$R/usb.log
unset FF802_SIM_INIT_ERR FF802_SIM_LAYOUT FF802_SIM_OPEN_ERR FF802_SIM_KDRV \
      FF802_SIM_CLAIM_ERR FF802_SIM_WRITE_ERR FF802_SIM_WRITE_SHORT \
      FF802_SIM_REPLUG_ON_OPEN FF802_SIM_UNPLUG_ON_OPEN FF802_SIM_UNPLUG_ON_WRITE \
      FF802_SIM_WRITE_DELAY_MS FF802_SIM_REENUM FF802_SIM_REENUM_AFTER \
      FF802_SIM_PORT_STUCK FF802_SIM_DISABLE_SWITCH

dev() { # dev <name> <vid> <pid> <devnum>
    d=$DEVS/$1; mkdir -p "$d"
    echo "$2" > "$d/idVendor"; echo "$3" > "$d/idProduct"; echo 3 > "$d/busnum"
    echo "$4" > "$d/devnum"; echo 480 > "$d/speed"; echo RME > "$d/manufacturer"
    echo "Fireface 802 (24047128)" > "$d/product"; echo 1 > "$d/bConfigurationValue"
}
reset() { rm -rf -- "${R:?}"; mkdir -p "$DEVS" "$R/var/lib/ff802-cc-auto" "$R/run/ff802-cc-auto"; }
prop() { # proprietary unit with a resettable hub port
    reset; dev "$PORT" 2a39 3fcd 18
    mkdir -p "$HUBPORT"; echo 0 > "$HUBPORT/disable"; ln -s "../../../$PORT" "$HUBPORT/device"
}
cc() { # unit in CC mode: interface 3 USB-MIDI bound to snd-usb-audio, card 1 idle
    reset; dev "$PORT" 0424 3fdd 19
    mkdir -p "$IF3/ep_07" "$R/sys/bus/usb/drivers/snd-usb-audio" "$DEVS/$PORT:1.0/sound/card1"
    echo 01 > "$IF3/bInterfaceClass"; echo 03 > "$IF3/bInterfaceSubClass"
    echo 02 > "$IF3/ep_07/bmAttributes"; echo 0200 > "$IF3/ep_07/wMaxPacketSize"
    echo out > "$IF3/ep_07/direction"
    ln -s "../../../../bus/usb/drivers/snd-usb-audio" "$IF3/driver"
    echo 1 > "$DEVS/$PORT:1.0/sound/card1/number"
    mkdir -p "$R/proc/asound/card1/pcm0p/sub0" "$R/proc/asound/card1/pcm0c/sub0"
    echo closed > "$R/proc/asound/card1/pcm0p/sub0/status"
    echo closed > "$R/proc/asound/card1/pcm0c/sub0/status"
}
cct() { # cct <args...>: run without a terminal, print the exit code
    env FF802_AUTO_ROOT="$R" "$SIM" "$@" < /dev/null > "$T/out.txt" 2>&1
    echo $?
}
writes() { n=$(grep -c '^write ' "$LOG" 2>/dev/null); echo "${n:-0}"; }
calls() { grep -v '^list\|^layout' "$LOG" 2>/dev/null | tr '\n' ';'; }

# --- help ------------------------------------------------------------------------------
reset
rc=$(cct --help)
ok "--help: no confirmation word, no 'interactive' requirement" \
    '[ "$rc" = 0 ] && ! grep -qi "confirm\|interactive\|Type ENABLE\|Type DISABLE" "$T/out.txt" &&
     grep -q "final re-check before sending failed" "$T/out.txt"'

# --- enable ------------------------------------------------------------------------------
prop
rc=$(cct check)
ok "check: diagnosis only, nothing claimed or written" \
    '[ "$rc" = 0 ] && [ "$(writes)" = 0 ] && ! grep -q "^claim" "$LOG"'

prop
rc=$(FF802_SIM_REENUM=cc cct enable)
ok "enable without a terminal: no prompt, one transfer 01 00 44 BD, port reset, back in CC mode, exit 0" \
    '[ "$rc" = 0 ] && [ "$(writes)" = 1 ] &&
     [ "$(calls)" = "init;open 3:18;kdrv if 1;claim if 1;write ep=0x0C bytes=01 00 44 BD bus=3 addr=18 timeout=1000;release if 1;close;exit;port off 2000 ms disable=1;port on disable=0;sim: $PORT re-enumerated (cc) as devnum 19 after 3 polls;" ] &&
     grep -q "^Switched: $PORT is now 0424:3fdd" "$T/out.txt" &&
     ! grep -qi "type ENABLE\|interactive terminal\|anything else aborts" "$T/out.txt" &&
     grep -q "The command is sent exactly once and is not retried." "$T/out.txt"'

prop
rc=$(printf 'no\nno\n' | env FF802_AUTO_ROOT="$R" FF802_SIM_REENUM=cc "$SIM" enable > "$T/out.txt" 2>&1; echo $?)
ok "enable ignores whatever is on stdin (nothing is read): sent once" '[ "$rc" = 0 ] && [ "$(writes)" = 1 ]'

prop
rc=$(cct --no-port-reset enable)
ok "enable --no-port-reset: one transfer, no port reset, exit 0" \
    '[ "$rc" = 0 ] && [ "$(writes)" = 1 ] && ! grep -q "^port off" "$LOG" && grep -q "disconnect the device" "$T/out.txt"'

prop; chmod 0444 "$HUBPORT/disable"
rc=$(cct enable)
ok "enable, hub port not writable: refused before USB, exit 3, nothing written" \
    '[ "$rc" = 3 ] && [ ! -e "$LOG" ] && grep -q "cannot be written" "$T/out.txt"'
chmod 0644 "$HUBPORT/disable"

reset
rc=$(cct enable)
ok "enable without a unit: exit 1, nothing opened" '[ "$rc" = 1 ] && [ ! -e "$LOG" ]'

prop; dev 3-2.4.1.1.4 2a39 3fcd 20
rc=$(cct enable)
ok "enable with two units and no --device: exit 1, never chosen silently" '[ "$rc" = 1 ] && [ "$(writes)" = 0 ]'

prop
rc=$(FF802_SIM_REPLUG_ON_OPEN=1 cct enable)
ok "enable: the device reconnects after open: sent once, then the port is NOT reset (other device), exit 6" \
    '[ "$rc" = 6 ] && [ "$(writes)" = 1 ] && ! grep -q "^port off" "$LOG" &&
     grep -q "not the one the command was sent to; port not reset" "$T/out.txt"'

prop; dev 3-2.4.1.1.4 2a39 3fcd 20
rc=$(cct --device 3:20 enable)
ok "enable --device of a unit without a resettable port: refused before USB, exit 3" \
    '[ "$rc" = 3 ] && [ ! -e "$LOG" ]'

prop
rc=$(FF802_SIM_WRITE_ERR=timeout cct enable)
ok "enable: transfer fails: exit 4, exactly one attempt, no retry, no port reset" \
    '[ "$rc" = 4 ] && [ "$(writes)" = 1 ] && ! grep -q "^port off" "$LOG"'

prop
rc=$(FF802_SIM_KDRV=1 cct enable)
ok "enable: kernel driver on interface 1: exit 3, nothing written" '[ "$rc" = 3 ] && [ "$(writes)" = 0 ]'

prop
rc=$(FF802_SIM_REENUM=prop cct enable)
ok "enable: unit comes back in proprietary mode: exit 6, sent once, nothing retried" \
    '[ "$rc" = 6 ] && [ "$(writes)" = 1 ] && [ "$(grep -c "^port off" "$LOG")" = 1 ]'

# --- disable -----------------------------------------------------------------------------
cc
rc=$(FF802_SIM_DISABLE_SWITCH=1 cct disable)
ok "disable without a terminal: no prompt, one 16-byte transfer on ep 0x07, proprietary mode, exit 0" \
    '[ "$rc" = 0 ] && [ "$(writes)" = 1 ] && grep -q "^write ep=0x07 bytes=" "$LOG" &&
     [ "$(grep "^write ep=0x07" "$LOG" | sed "s/.*bytes=\([0-9A-F ]*\) bus=.*/\1/" | wc -w)" = 16 ] &&
     grep -q "^Switched: $PORT is now 2a39:3fcd" "$T/out.txt" &&
     ! grep -qi "type DISABLE\|interactive terminal\|anything else aborts" "$T/out.txt"'
ok "disable sends exactly the tested command bytes" \
    '[ "$(grep "^write ep=0x07" "$LOG" | sed "s/.*bytes=\([0-9A-F ]*\) bus=.*/\1/")" = "$(sed -n "s/^.*: \([0-9A-F ]*\)\$/\1/p" "$T/out.txt" | head -n 1)" ]'

cc; echo on > "$R/var/lib/ff802-cc-auto/mode"
rc=$(cct disable)
ok "disable while the automation is on: refused, exit 3, nothing opened" \
    '[ "$rc" = 3 ] && [ ! -e "$LOG" ] && grep -qi "automat" "$T/out.txt"'

cc; echo "state: RUNNING" > "$R/proc/asound/card1/pcm0p/sub0/status"
rc=$(cct disable)
ok "disable while audio is running: refused, exit 3, nothing opened" '[ "$rc" = 3 ] && [ ! -e "$LOG" ] && grep -q "RUNNING" "$T/out.txt"'

cc; rm "$IF3/driver"; ln -s "../../../../bus/usb/drivers/usbfs" "$IF3/driver"
rc=$(cct disable)
ok "disable: interface 3 not bound to snd-usb-audio: refused, exit 3" '[ "$rc" = 3 ] && [ ! -e "$LOG" ]'

reset
rc=$(cct disable)
ok "disable without a unit in CC mode: exit 1, nothing opened" '[ "$rc" = 1 ] && [ ! -e "$LOG" ]'

cc
rc=$(FF802_SIM_REPLUG_ON_OPEN=1 cct disable)
ok "disable: the device reconnects after open: final re-check refuses, exit 5, nothing written" \
    '[ "$rc" = 5 ] && [ "$(writes)" = 0 ] && grep -q "nothing sent" "$T/out.txt"'

cc
rc=$(FF802_SIM_WRITE_ERR=pipe cct disable)
ok "disable: transfer fails: exactly one attempt, no retry, exit 4" '[ "$rc" = 4 ] && [ "$(writes)" = 1 ]'

cc
rc=$(cct disable)
ok "disable: unit does not switch: exit 6 after the wait, sent once, nothing retried" \
    '[ "$rc" = 6 ] && [ "$(writes)" = 1 ] && grep -q "nothing was retried" "$T/out.txt"'

# --- program and source ----------------------------------------------------------------------
ok "simulation build links no libusb" '! "$NM" -D --undefined-only "$SIM" | grep -q " libusb_"'
ok "source: no terminal check, no reading of an answer" \
    '! grep -Eq "isatty|fgets|getline|scanf|CONFIRM_WORD|confirm_answer_ok" "$SRC/tools/ff802_cc.c"'

echo "$checks checks, $fails failures"
[ "$fails" -eq 0 ]
