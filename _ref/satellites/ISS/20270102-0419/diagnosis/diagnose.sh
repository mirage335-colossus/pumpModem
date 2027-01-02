#!/usr/bin/env bash
# From repository root. Diagnostic only. Same public profile, UTC search and thresholds.
set -eu
src=${1:?early Ntx-raw fixture}
h=${2:?study harness directory}
out=${3:?fresh writable output directory}
mkdir "$out"
mkdir "$out/no-steering"
cp "$src"/{session.txt,capture.f32le} "$out/no-steering/"
LC_ALL=C awk -F '\t' 'BEGIN {OFS="\t"}
NR==1 {if($18!="if_low_hz"||$19!="if_high_hz"||$20!="if_prior_hz")exit 2; print;next}
$16==1 {if($18!=-2500||$19!=2500||$20!=0)exit 3; $18=$19=0; changed++}
{print} END {if(changed<1)exit 4}' "$src/capture.tsv" > "$out/no-steering/capture.tsv"
sha256sum "$src"/{session.txt,capture.tsv,capture.f32le} "$out/no-steering"/{session.txt,capture.tsv,capture.f32le} "$h/test_matrix_capture_replay_iss" > "$out/inputs.sha256"
pilot(){
  local label=$1 input=$2 hz=$3 date_shift=$4
  local code=0
  (nice -n 15 env ISS_ALL=0 bash "$h/check.sh" "$input" "$hz" "$date_shift" 0 word 878351737 1004) >"$out/$label.log" 2>&1 || code=$?
  echo "exit=$code" >> "$out/$label.log"
  echo "$label"
  tail -4 "$out/$label.log"
}
pilot no-steering-original-clock "$out/no-steering" 0 0
pilot scout-corrected-clock "$src" 0 -.046
pilot no-steering-corrected-clock "$out/no-steering" 0 -.046
pilot fitted-frequency-corrected-clock "$out/no-steering" 75 -.046
