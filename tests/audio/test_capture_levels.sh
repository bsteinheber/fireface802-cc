#!/bin/sh
# Test of tools/hw-test/ff802-capture-levels.sh with generated raw captures
# (s32 little endian, interleaved): known levels per channel, silence,
# mono files and odd od line widths. No audio device is used.
#
# Usage: test_capture_levels.sh <project source dir> <scratch dir>
set -u
SRC=$1; T=$2
TOOL=$SRC/tools/hw-test/ff802-capture-levels.sh
rm -rf "$T"; mkdir -p "$T"
fails=0; n=0
ok() { n=$((n + 1)); if eval "$2"; then echo "ok   $1"; else echo "FAIL $1"; fails=$((fails + 1)); fi; }

# raw <file> <channels> <frames> <awk expression for the value of channel c in frame f>
raw() {
    awk -v ch="$2" -v nf="$3" "BEGIN { for (f = 0; f < nf; f++) for (c = 0; c < ch; c++) { v = int($4); if (v < 0) v += 4294967296;
        printf \"%c%c%c%c\", v % 256, int(v / 256) % 256, int(v / 65536) % 256, int(v / 16777216) % 256 } }" > "$1"
}
lvl() { awk -v c="$2" '$1 == c { print $2 "|" $3 }' "$1"; }

# 22 channels, 1000 frames: channel 8 a full scale square wave (0 dBFS peak
# and RMS), channel 9 constant 1/10 of full scale (-20 dBFS), channel 10
# alternating +-1/100 (-40 dBFS), everything else zero.
LC_ALL=C raw "$T/a.raw" 22 1000 '(c == 8 ? (f % 2 ? -2147483647 : 2147483647) : c == 9 ? 214748365 : c == 10 ? (f % 2 ? -21474836 : 21474836) : 0)'
sh "$TOOL" "$T/a.raw" > "$T/a.txt" 2> "$T/a.err"
ok "22 channel file: 1000 frames, 22 channels reported" \
    'grep -q "^1000 frames (0.02 s at 48 kHz), 22 channels$" "$T/a.txt" && [ "$(grep -Ec "^[ 0-9]{2} " "$T/a.txt")" = 22 ] && [ ! -s "$T/a.err" ]'
ok "full scale square wave: 0 dBFS peak and RMS on channel 8 (shown as -0.0)" '[ "$(lvl "$T/a.txt" 8)" = "-0.0|-0.0" ]'
ok "constant 1/10 of full scale: -20.0 dBFS on channel 9" '[ "$(lvl "$T/a.txt" 9)" = "-20.0|-20.0" ]'
ok "+-1/100 of full scale: -40.0 dBFS on channel 10" '[ "$(lvl "$T/a.txt" 10)" = "-40.0|-40.0" ]'
ok "digital silence is -inf on all other channels" \
    '[ "$(awk "\$1 ~ /^[0-9]+\$/ && \$1 != 8 && \$1 != 9 && \$1 != 10 && \$2 == \"-inf\" && \$3 == \"-inf\"" "$T/a.txt" | wc -l)" = 19 ]'

# mono file (one source): channel argument 1
LC_ALL=C raw "$T/m.raw" 1 480 '214748365'
sh "$TOOL" "$T/m.raw" 1 > "$T/m.txt" 2>&1
ok "mono file: one channel, -20.0 dBFS" \
    'grep -q "^480 frames (0.01 s at 48 kHz), 1 channels$" "$T/m.txt" && [ "$(lvl "$T/m.txt" 0)" = "-20.0|-20.0" ]'

# an incomplete last frame is reported, not counted
head -c $((22 * 4 * 3 + 8)) "$T/a.raw" > "$T/t.raw"
sh "$TOOL" "$T/t.raw" > "$T/t.txt" 2> "$T/t.err"
ok "incomplete last frame: 3 frames counted, warning about 2 values" \
    'grep -q "^3 frames" "$T/t.txt" && grep -q "2 trailing values" "$T/t.err"'

# usage errors
sh "$TOOL" > /dev/null 2>&1; rc=$?
ok "no argument: usage, exit 2" '[ "$rc" = 2 ]'
sh "$TOOL" "$T/missing.raw" > /dev/null 2>&1; rc=$?
ok "missing file: exit 2" '[ "$rc" = 2 ]'
: > "$T/e.raw"; sh "$TOOL" "$T/e.raw" > /dev/null 2>&1; rc=$?
ok "empty file: error" '[ "$rc" != 0 ]'

echo "$n checks, $fails failures"
[ "$fails" = 0 ]
