#!/bin/sh
# ff802-inputs-hwtest.sh: recording checks of the four mono sources
# "Analog Input 9".."12" (UCM profile 0.4.0) on the Kubuntu host. Run as
# the desktop user in the Plasma session; plays nothing, changes nothing
# (no volume, no default device, no mixer register).
#
#   tools/hw-test/ff802-inputs-hwtest.sh sources
#        list the four Fireface sources (name, description, volume, mute)
#   tools/hw-test/ff802-inputs-hwtest.sh record <9..12> [<seconds>] [<dir>]
#        play the instrument at input <n> during the recording: records the
#        four sources AT THE SAME TIME (default 6 s), prints the level of
#        each and checks that only source <n> carries the signal: it must
#        be the loudest and at least 20 dB above each other source
#        (crosstalk check). Raw files stay in <dir> (default
#        build-diag-inputs/hwtest-<time>).
#
# Evaluation: tools/hw-test/ff802-capture-levels.sh (RMS in dBFS).
# Exit status: 0 passed, 1 check failed, 2 usage or missing tool/source.
# Test overrides: FF802_HWTEST_LEVELS (path of the level script).

set -u
LC_ALL=C
export LC_ALL

HERE=$(cd "$(dirname "$0")" && pwd)
LEVELS=${FF802_HWTEST_LEVELS:-$HERE/ff802-capture-levels.sh}
MARGIN=20

die() { echo "ff802-inputs-hwtest: $*" >&2; exit 2; }
src_name() { # src_name <9..12>: node name of the source of that input
    pactl list sources short 2>/dev/null | awk '{ print $2 }' |
        grep "^alsa_input\.usb-RME_Fireface_802.*\.HiFi__Mic$(($1 - 8))__source\$" | head -n 1
}

case ${1:-} in
sources)
    command -v pactl > /dev/null 2>&1 || die "pactl not found"
    n=0
    for i in 9 10 11 12; do
        s=$(src_name "$i")
        if [ -z "$s" ]; then echo "Analog Input $i: MISSING"; continue; fi
        n=$((n + 1))
        pactl list sources 2>/dev/null | awk -v want="$s" -v i="$i" '
            /^[[:space:]]*Name: / { cur = $2 }
            cur == want && /^[[:space:]]*Description: / { sub(/^[[:space:]]*Description: /, ""); d = $0 }
            cur == want && /^[[:space:]]*Mute: / { m = $2 }
            cur == want && /^[[:space:]]*Volume: / && v == "" { v = $5 }
            END { printf "Analog Input %s: %s | %s | volume %s | mute %s\n", i, want, d, v, m }'
    done
    [ "$n" = 4 ] && echo "four Fireface sources present" || { echo "expected four Fireface sources, found $n"; exit 1; }
    ;;
record)
    in=${2:-}
    case $in in 9|10|11|12) ;; *) die "usage: record <9..12> [<seconds>] [<dir>]" ;; esac
    secs=${3:-6}
    case $secs in ''|*[!0-9]*) die "seconds must be a number" ;; esac
    dir=${4:-$HERE/../../build-diag-inputs/hwtest-$(date +%Y%m%d-%H%M%S)}
    command -v pw-record > /dev/null 2>&1 || die "pw-record not found"
    [ -r "$LEVELS" ] || die "level script not found: $LEVELS"
    mkdir -p "$dir" || die "cannot create $dir"
    for i in 9 10 11 12; do [ -n "$(src_name "$i")" ] || die "source of Analog Input $i not found"; done
    echo "recording the four sources for $secs s; play at input $in now"
    pids=""
    for i in 9 10 11 12; do
        timeout -s INT "$secs" pw-record --raw --format s32 --rate 48000 --channels 1 \
            --target "$(src_name "$i")" "$dir/in$in-src$i.raw" > "$dir/in$in-src$i.log" 2>&1 &
        pids="$pids $!"
    done
    for p in $pids; do wait "$p"; done
    fails=0; want=""; best=""; bestv=-999
    for i in 9 10 11 12; do
        f=$dir/in$in-src$i.raw
        r=$(sh "$LEVELS" "$f" 1 2>/dev/null | awk '$1 == "0" { print $3 }')
        [ -n "$r" ] || r=missing
        echo "Analog Input $i: RMS $r dBFS"
        eval "rms_$i=\$r"
        [ "$i" = "$in" ] && want=$r
    done
    if [ "$want" = missing ] || [ "$want" = -inf ]; then
        echo "FAIL no signal on Analog Input $in"; exit 1
    fi
    for i in 9 10 11 12; do
        [ "$i" = "$in" ] && continue
        eval "o=\$rms_$i"
        [ "$o" = -inf ] && continue
        if [ "$o" = missing ]; then echo "FAIL no recording of Analog Input $i"; fails=$((fails + 1)); continue; fi
        d=$(awk -v a="$want" -v b="$o" 'BEGIN { printf "%.1f", a - b }')
        if awk -v d="$d" -v m="$MARGIN" 'BEGIN { exit !(d >= m) }'; then
            echo "ok   Analog Input $in is $d dB above Analog Input $i"
        else
            echo "FAIL Analog Input $in is only $d dB above Analog Input $i (crosstalk or wrong input)"
            fails=$((fails + 1))
        fi
    done
    echo "raw files: $dir"
    [ "$fails" = 0 ] && echo "passed: signal of input $in only on Analog Input $in" || exit 1
    ;;
*)
    sed -n '2,19p' "$0" | sed 's/^# \{0,1\}//'
    exit 2
    ;;
esac
