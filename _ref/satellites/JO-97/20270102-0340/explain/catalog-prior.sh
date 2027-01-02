#!/usr/bin/env bash
# The sole comparison arm. Use public catalog prior instead of measured centers.
set -euo pipefail
source=${1:?early FW-raw folder}
h=${2:?compiled JO-97 harness folder}
out=${3:?new result folder}
mkdir "$out"
cp "$source/session.txt" "$source/capture.f32le" "$out/"
LC_ALL=C awk -F '\t' 'BEGIN {OFS="\t"}
NR==1 {if($12!="offset_hz"||$18!="if_low_hz"||$27!="applied_audio_center_hz")exit 2;print;next}
$16==1 {
  if ($20!=-1700) exit 4
  $12=sprintf("%.17g",$12+$20)
  $27=sprintf("%.17g",$27+$20)
  $18=$19=$20=0
  changed++
}
{print}
END {if(changed<1)exit 3}' "$source/capture.tsv" >"$out/capture.tsv"
sha256sum "$source"/{session.txt,capture.tsv,capture.f32le} "$out"/{session.txt,capture.tsv,capture.f32le} "$h/test_matrix_capture_replay_jo97"
nice -n 12 env JO97_ALL=0 bash "$h/check.sh" "$out" 0 0 0 word 878350546 1004
