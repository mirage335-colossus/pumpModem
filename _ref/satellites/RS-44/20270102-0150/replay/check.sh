#!/usr/bin/env bash
# Invoke as check.sh SITE-VARIANT MIXER_SHIFT UTC_SHIFT NOISE_RMS word|none
set -eu
out=${RS44_WORK:-"$PWD/local-evidence/rs44-20270102"}
test "$#" = 5
export TIMEFORMAT='real=%3R user=%3U system=%3S'
printf 'fixture=%s mixer_shift=%s utc_shift=%s RMS=%s expectation=%s\n' "$@"
time "$out/harness/test_matrix_capture_replay_live" --rs44 "$out/trials/$1" "$2" "$3" "$4" "$5" 878347131 1004
