#!/usr/bin/env bash
# Run from repository root with trials/geometry directories and a writable output.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
trials=${1:?raw trial root}
geometry=${2:?orbit directory}
out=${3:?writable output folder}
mkdir -p "$out/work"
export TMPDIR="$out/work" LC_ALL=C
c++ -std=c++20 -O2 -Wall -Wextra "$here/survey.cpp" -l:libfftw3f.so.3 -o "$out/work/survey"
c++ -std=c++20 -O2 -Wall -Wextra "$here/summary.cpp" -o "$out/work/summary"
printf 'site\tperiod\tfirst_frame\texclusive_end\tframes\tstrongest_ge13\tstrong_within_250Hz\tbest_Doppler_100Hz\tbest_fixed_100Hz\tmedian_residual_Hz\tresidual_MAD_Hz\tfixed_MAD_Hz\tmedian_core_dB\tcore_ge3\tmedian_skirts_dB\tother_ge13\tother_Doppler_100Hz\tother_fixed_100Hz\tmax_other_dB\n' > "$out/summary.tsv"
: > "$out/inputs.sha256"
for site in Ntx OR OR2;do
  f="$trials/$site-raw"
  sha256sum "$f"/{capture.tsv,capture.f32le} "$geometry/$site.orbit" >> "$out/inputs.sha256"
  "$out/work/survey" "$f" "$geometry/$site.orbit" > "$out/$site.tsv"
  "$out/work/summary" "$out/$site.tsv" "$site" >> "$out/summary.tsv"
done
