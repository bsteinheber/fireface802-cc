#!/bin/sh
# Host recording check tools/hw-test/ff802-inputs-hwtest.sh with test
# doubles for pactl and pw-record (no PipeWire, no audio device): source
# lookup, simultaneous recording of the four sources, level evaluation,
# crosstalk verdict, missing sources, usage.
#
# Usage: test_inputs_hwtest.sh <project source dir> <scratch dir>
set -u
SRC=$1; T=$2
TOOL=$SRC/tools/hw-test/ff802-inputs-hwtest.sh
case $T in */hwtest-scratch) ;; *) echo "refusing unexpected scratch dir: $T" >&2; exit 2 ;; esac
rm -rf -- "${T:?}"; mkdir -p "$T/bin"
fails=0; n=0
ok() { n=$((n + 1)); if eval "$2"; then echo "ok   $1"; else echo "FAIL $1"; fails=$((fails + 1)); fi; }

FF=alsa_input.usb-RME_Fireface_802__24047128__B0CD044C8E751C8-00.HiFi
# pactl double: the four mono sources (FF802_TEST_SOURCES = their numbers)
cat > "$T/bin/pactl" <<'P'
#!/bin/sh
FF=alsa_input.usb-RME_Fireface_802__24047128__B0CD044C8E751C8-00.HiFi
case "$*" in
"list sources short")
    echo "50	alsa_input.pci-0000_00_1f.3.analog-stereo	PipeWire	s32le 2ch 48000Hz	SUSPENDED"
    for k in ${FF802_TEST_SOURCES-1 2 3 4}; do echo "6$k	${FF}__Mic${k}__source	PipeWire	s24-3le 1ch 48000Hz	SUSPENDED"; done ;;
"list sources")
    for k in ${FF802_TEST_SOURCES-1 2 3 4}; do
        printf 'Source #6%s\n\tName: %s__Mic%s__source\n\tDescription: Fireface 802 (24047128) Analog Input %s\n\tMute: no\n\tVolume: mono: 65536 / 100%% / 0.00 dB\n' "$k" "$FF" "$k" "$((k + 8))"
    done ;;
*) exit 1 ;;
esac
P
# pw-record double: writes 4800 frames s32 mono; amplitude by target:
# FF802_TEST_LOUD = the Mic number with the signal (1/4 of full scale),
# FF802_TEST_LEAK = Mic number with crosstalk (1/100), others 1/100000
cat > "$T/bin/pw-record" <<'P'
#!/bin/sh
tgt=""; out=""
while [ $# -gt 0 ]; do case $1 in --target) tgt=$2; shift 2 ;; --*) case $1 in --raw) shift ;; *) shift 2 ;; esac ;; *) out=$1; shift ;; esac; done
k=${tgt##*__Mic}; k=${k%%__source}
a=21474; [ "$k" = "${FF802_TEST_LEAK:-x}" ] && a=21474836; [ "$k" = "${FF802_TEST_LOUD:-x}" ] && a=536870912
echo "$tgt" >> "$(dirname "$out")/targets.log"
LC_ALL=C awk -v a="$a" 'BEGIN { for (i = 0; i < 4800; i++) { v = (i % 2) ? -a : a; if (v < 0) v += 4294967296
    printf "%c%c%c%c", v % 256, int(v / 256) % 256, int(v / 65536) % 256, int(v / 16777216) % 256 } }' > "$out"
P
chmod +x "$T/bin/pactl" "$T/bin/pw-record"
export PATH="$T/bin:$PATH"

sh "$TOOL" sources > "$T/s.txt" 2>&1; rc=$?
ok "sources: four Fireface sources with description, volume, mute" \
    '[ "$rc" = 0 ] && grep -q "four Fireface sources present" "$T/s.txt" &&
     grep -q "^Analog Input 9: ${FF}__Mic1__source | Fireface 802 (24047128) Analog Input 9 | volume 100% | mute no$" "$T/s.txt" &&
     grep -q "^Analog Input 12: ${FF}__Mic4__source " "$T/s.txt"'
FF802_TEST_SOURCES="1 2 4" sh "$TOOL" sources > "$T/s3.txt" 2>&1; rc=$?
ok "sources: a missing source is reported, exit 1" '[ "$rc" = 1 ] && grep -q "^Analog Input 11: MISSING" "$T/s3.txt"'

for i in 9 10 11 12; do
    k=$((i - 8))
    FF802_TEST_LOUD=$k sh "$TOOL" record "$i" 1 "$T/r$i" > "$T/r$i.txt" 2>&1; rc=$?
    ok "record $i: the four sources at once, signal only on Analog Input $i, passed" \
        '[ "$rc" = 0 ] && grep -q "^passed: signal of input $i only on Analog Input $i" "$T/r$i.txt" &&
         grep -q "^Analog Input $i: RMS -12.0 dBFS" "$T/r$i.txt" && [ "$(grep -c "^ok " "$T/r$i.txt")" = 3 ] &&
         [ "$(sort -u "$T/r$i/targets.log" | wc -l)" = 4 ] && [ "$(ls "$T/r$i"/*.raw | wc -l)" = 4 ]'
done
FF802_TEST_LOUD=2 FF802_TEST_LEAK=3 sh "$TOOL" record 10 1 "$T/x" > "$T/x.txt" 2>&1; rc=$?
ok "record: crosstalk on another source (28 dB below) is still within the margin" '[ "$rc" = 0 ]'
FF802_TEST_LOUD=3 sh "$TOOL" record 10 1 "$T/w" > "$T/w.txt" 2>&1; rc=$?
ok "record: the signal arrives on another source: FAIL, exit 1" \
    '[ "$rc" = 1 ] && grep -q "^FAIL Analog Input 10 is only -[0-9.]* dB above Analog Input 11" "$T/w.txt"'
FF802_TEST_LOUD=1 FF802_TEST_LEAK=1 sh "$TOOL" record 9 1 "$T/y" > /dev/null 2>&1; rc=$?
ok "record: unchanged by an irrelevant leak setting on the same source" '[ "$rc" = 0 ]'
FF802_TEST_SOURCES="1 2 3" sh "$TOOL" record 9 1 "$T/z" > "$T/z.txt" 2>&1; rc=$?
ok "record: a missing source stops before recording, exit 2" '[ "$rc" = 2 ] && [ ! -e "$T/z/targets.log" ]'
for a in "" "record" "record 8" "record 13" "record 9 x" "play"; do
    # shellcheck disable=SC2086
    sh "$TOOL" $a > /dev/null 2>&1; rc=$?
    ok "arguments '$a': usage error" '[ "$rc" = 2 ]'
done
ok "the script plays nothing and sets nothing (no pw-play, wpctl set-*, pactl set-*, amixer)" \
    '! grep -Eq "pw-play|pw-cat --playback|wpctl set-|pactl set-|amixer|aplay|speaker-test" "$TOOL"'

echo "$n checks, $fails failures"
[ "$fails" = 0 ]
