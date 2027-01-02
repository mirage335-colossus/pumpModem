#!/usr/bin/env bash
# Measure a raw or shifted fixture and make a stress variant with fixed headroom.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
work=${AO73_SCORE_WORK:-"$here"}
export JO97_IF_WORK="$work/work"
export AO73_IF_WORK="$work/work"
export TMPDIR="$work/work"
tools=_ref/satellites/JO-97/20270102-0340/if-snr
source=${1:?fixture}
prefix=${2:?analysis prefix}
paired="$tools/paired.sh"
if [[ $prefix == *-drift ]]; then paired="$here/paired-drift.sh"; fi
label=${3:?target penalty in dB}
[[ $label =~ ^[0-9]+([.][0-9]+)?$ ]]
raw=${4:-"$source"}
shift=${5:-0}
[[ $shift =~ ^[+-]?[0-9]+([.][0-9]+)?$ ]]
if (( $# != 3 && $# != 5 )); then exit 2; fi
base=${source##*/}
name="$base-n$label"
mkdir -p "$work"/{work,snr,receipts,noise}
bash "$paired" "$source" "$raw" "$prefix" "$shift" > "$work/snr/$base.$$.log"
mv "$work/snr/$base.$$.log" "$work/snr/$base.log"
rms=$(awk -v penalty="$label" '
  /^baseline whole 20hz / {
    for (i=1;i<=NF;i++) if ($i ~ /^noise_rms_equal_flanks=/) {
      split($i, a, "="); x=a[2]*sqrt(10^(penalty/10)-1);
      if (!(x>0 && x<=1)) exit 1;
      printf "%.10g", x; found=1;
    }
  }
  END { if (!found) exit 1 }
' "$work/snr/$base.log")
test ! -e "$work/noise/$name"
gain=0.125
bash "$tools/noise.sh" "$source" "$work/noise/$name" "$rms" "$gain" > "$work/receipts/$name.log"
bash "$paired" "$source" "$raw" "$prefix" "$shift" "$work/noise/$name" "$rms" "$gain" > "$work/snr/$name.log"
tail -1 "$work/snr/$name.log"
