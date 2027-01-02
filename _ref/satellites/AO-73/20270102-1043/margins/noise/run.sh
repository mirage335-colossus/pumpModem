#!/bin/bash
# Run from the repository root. No transmitter access.
set -euo pipefail
r=_ref/satellites/AO-73/20270102-1043
w=$(realpath -e -- "${1:?prepared scratch}")
raw=$w/live/trials/FW-raw
export AO73_SCORE_WORK="$w" AO73_ALL=0
if [[ $# = 1 ]]; then
    if [[ ! -e "$w/results/raw.log" ]]; then
        bash "$w/native/score.sh" raw "$raw" word 878362836 1004
    fi
    grep -q 'ordinal=878362836 score=9.52757.*payload=1004' "$w/results/raw.log"
    grep -q 'DATA=1 complete=1 gui_complete=1 gui_pass_end_complete=1' "$w/results/raw.log"
    for db in 0.1 0.25 1 3; do
        for seed in {45001..45006}; do echo "$seed $db"; done
    done | xargs -r -n 2 -P 3 bash "$0" "$w"
    exit
fi
[[ $# = 3 && $2 =~ ^4500[1-6]$ && $3 =~ ^(0[.]1|0[.]25|1|3)$ ]]
export AO73_NOISE_SEED=$2
db=$3
label="s${2}d${db/./p}"
out=$w/noise/$label
log=$w/measurements/$label.log
test ! -e "$out"
test ! -e "$log"
rms=$(awk -v loss="$db" '/^baseline whole 20hz / {split($NF,f,"="); x=f[2]*sqrt(10^(loss/10)-1); if (!(x>0&&x<=1)) exit 1; printf "%.10g",x}' "$w/measurements/baseline.log")
{
    echo "label=$label target=$db seed=$2 rms=$rms"
    "$w/bin/noise" "$raw" "$out" "$rms" 0.125
    for f in session.txt capture.tsv; do cmp "$raw/$f" "$out/$f"; done
    for track in FW-drift fine/FW-drift; do
        echo "track=$track"
        "$w/bin/paired" "$raw" "$raw" "$r/strength/$track" 0 "$out" "$rms" 0.125
    done
} > "$log" 2>&1
grep -q 'samples=26687999 .*outside_unit_range=0' "$log"
test "$(grep -c "all_samples_match=1 seed=$2 " "$log")" = 2
if ! bash "$w/native/score.sh" "$label" "$out" word 878362836 1004; then
    grep -q '^SUMMARY .*DATA=0 ' "$w/results/$label.log" || exit 2
    grep -q '^exit=1$' "$w/results/$label.log" || exit 2
fi
echo "$label $(grep -Eo '(DATA|maximum|complete)=[^ ]+' "$w/results/$label.log"|head -2|xargs)"
