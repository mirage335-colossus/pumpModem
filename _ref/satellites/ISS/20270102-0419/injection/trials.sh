#!/usr/bin/env bash
# Run only in a private, writable study copy. Never transmits.
set -euo pipefail
d=$(cd -- "$(dirname -- "$0")" && pwd)
out="${ISS_INJECTION_WORK:-$d}"
runner="${ISS_HARNESS:-$d/../harness}/check.sh"
mkdir -p "$out/trials"
name=${1:?case name}
expect=word
clock=0
case "$name" in
  background) fixture=OR-0; expect=none ;;
  weak)
    # Reconstruct the exploratory unpadded projection exactly from center.
    # Retain the existing receiver input above unit magnitude outside DATA.
    fixture=weak
    mkdir "$out/trials/weak"
    cp "$out/trials/center/"{capture.tsv,session.txt} "$out/trials/weak/"
    echo 'SYNTHETIC historical prepass control. Twice the padded center samples.' > "$out/trials/weak/SYNTHETIC.txt"
    "$d/verify" "$out/trials" "$out/trials/weak/capture.f32le" > "$out/headroom.log"
    (cd "$out/trials/weak" && sha256sum -c "$d/weak.sha256")
    ;;
  center) args=(0 -8 0.5) ;;
  plus) args=(2300 -8 0.5) ;;
  minus) args=(-2300 -8 0.5) ;;
  weaker) args=(0 -16 0.5); expect=none ;;
  weaker-confirm) fixture=weaker ;;
  miss) args=(0 -50 0.5); expect=none ;;
  early) fixture=weak; expect=none; clock=-60 ;;
  *) echo "unknown control $name" >&2; exit 2 ;;
esac
test ! -e "$out/$name.log"
if [[ -z ${fixture:-} ]]; then
    fixture=$name
    nice -n 19 "$d/inject" "$out/trials/OR-0" "$out/trials/$name" 878351611 "${args[@]}" \
        > "$out/$name-inject.log" 2>&1
fi
for file in capture.tsv session.txt; do
    cmp "$out/trials/OR-0/$file" "$out/trials/$fixture/$file"
done
(cd "$out/trials/$fixture" && sha256sum session.txt capture.tsv capture.f32le) > "$out/$name.sha256"
rc=0
ISS_ALL=1 nice -n 19 bash "$runner" "$out/trials/$fixture" 0 "$clock" 0 "$expect" 878351611 1004 \
    > "$out/$name.log" 2>&1 || rc=$?
printf 'exit=%s\n' "$rc" >> "$out/$name.log"
cat "$out/$name.log"
exit "$rc"
