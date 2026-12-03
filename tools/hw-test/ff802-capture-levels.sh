#!/bin/sh
# ff802-capture-levels.sh - per-channel level of a raw capture of the
# Fireface 802 (read only; plays and records nothing itself).
#
#   ff802-capture-levels.sh <file.raw> [channels]
#
# <file.raw>: interleaved signed 32 bit little endian samples, as written
# by
#   pw-record --raw --format s32 --rate 48000 --channels 22 \
#     --channel-map AUX0,...,AUX21 -P '{ stream.dont-remix = true }' \
#     --target alsa_input.hw_<card>_0 <file.raw>
# (the hidden 22 channel node of the card: channel c = capture channel c)
# or by pw-record --channels 1 on one of the mono sources.
#
# Prints for every channel the peak and the RMS level in dBFS ("-inf" for
# digital silence). Used for the input measurement in docs/audio_inputs.md.
set -eu
[ $# -ge 1 ] && [ -r "$1" ] || { echo "usage: $0 <file.raw> [channels (default 22)]" >&2; exit 2; }
CH=${2:-22}
# Values are counted in order (not per output line), so the line width of
# od does not matter.
od -An -v -td4 "$1" | awk -v ch="$CH" '
    { for (i = 1; i <= NF; i++) { c = k % ch; k++; v = $i / 2147483648; s[c] += v * v; a = v < 0 ? -v : v; if (a > p[c]) p[c] = a } }
    function db(x) { return x > 0 ? sprintf("%7.1f", 20 * log(x) / log(10)) : "   -inf" }
    END {
        n = int(k / ch)
        if (n == 0) { print "no complete frame" > "/dev/stderr"; exit 1 }
        if (k % ch) printf "warning: %d trailing values ignored in the count\n", k % ch > "/dev/stderr"
        printf "%d frames (%.2f s at 48 kHz), %d channels\nch    peak     rms  (dBFS)\n", n, n / 48000, ch
        for (c = 0; c < ch; c++) printf "%2d %s %s\n", c, db(p[c]), db(sqrt(s[c] / n))
    }'
