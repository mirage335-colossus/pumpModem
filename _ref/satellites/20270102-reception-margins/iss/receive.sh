#!/usr/bin/env bash
# Three new public-calendar replays. The original −16 dB flat case has a retained receipt.
set -euo pipefail
dir=$(realpath "${1:?prepared directory}")
h=$(realpath "${2:?built private ISS harness directory}")
(cd "$dir/trials" && sha256sum --quiet -c "$dir/trials.sha256")
for name in late16 flat1765 late1765; do
  log=$dir/$name.log
  test ! -e "$log"
  status=0
  ISS_ALL=1 nice -n 19 bash "$h/check.sh" "$dir/trials/$name" 0 0 0 word 878351611 1004 > "$log" 2>&1 || status=$?
  echo "word_check_exit=$status" >> "$log"
  grep '^SUMMARY ' "$log"
  if [[ $status != 0 ]]; then
    grep -Fx 'ISS FM replay did not recover exactly one DATA word' "$log"
    grep -q ' DATA=0 ' "$log"
  fi
done
