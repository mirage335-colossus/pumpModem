#!/usr/bin/env bash
# Oracle diagnostic only. No antenna, operator, GUI or production reception claim.
# Invoke from repository root. OUTPUT must be a new, private writable directory.
set -euo pipefail
source=${1:?early FW-raw folder}
h=${2:?compiled JO-97 harness folder}
out=${3:?new result folder}
mkdir "$out"
cp "$source/session.txt" "$source/capture.f32le" "$out/"
# Interpolate the average fitted carrier offset at each minute center.
# Keep the public orbit, clock, sample maps, raw PCM, all 80-look searches,
# detector thresholds and unknown payload as in the native baseline.
LC_ALL=C awk -F '\t' 'BEGIN {OFS="\t"}
NR==1 {if($12!="offset_hz"||$18!="if_low_hz"||$27!="applied_audio_center_hz")exit 2;print;next}
$16==1 {
  t=$3-1798861918.208
  if      (t<90)  {s=20/60; off=-1954+s*(t-30)}
  else if (t<150) {s=12/60; off=-1934+s*(t-90)}
  else            {s=18/60; off=-1922+s*(t-150)}
  $12=sprintf("%.17g",$12+off)
  $13=sprintf("%.17g",$13+s)
  $18=$19=$20=0
  $27=sprintf("%.17g",$27+off)
  changed++
}
{print}
END {if(changed<1)exit 3}' "$source/capture.tsv" >"$out/capture.tsv"
sha256sum "$source"/{session.txt,capture.tsv,capture.f32le} "$out"/{session.txt,capture.tsv,capture.f32le} "$h/test_matrix_capture_replay_jo97"
nice -n 12 env JO97_ALL=0 bash "$h/check.sh" "$out" 0 0 0 word 878350546 1004
