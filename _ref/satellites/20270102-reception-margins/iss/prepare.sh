#!/usr/bin/env bash
# Run from repository root. The control background and weaker input are regenerated upstream.
set -euo pipefail
d=$(cd -- "$(dirname "$0")" && pwd)
archive=$(realpath _ref/satellites/ISS/20270102-0419)
src=$(realpath "${1:?ISS injection trials directory}")
out=${2:?new private output directory}
mkdir -p "$out"
out=$(realpath "$out")
export TMPDIR="$out"
mkdir "$out/trials"
for fixture in OR-0 weaker; do
  check=background; if [[ $fixture == weaker ]]; then check=weaker-confirm; fi
  (cd "$src/$fixture" && sha256sum -c "$archive/injection/$check.sha256" --quiet)
  cp -R --reflink=auto "$src/$fixture" "$out/trials/"
done
c++ -std=c++20 -O2 -ffp-contract=off -fno-fast-math -Wall -Wextra "$d/shape.cpp" -o "$out/shape"
"$out/shape" "$out/trials" > "$out/energy.tsv"
(cd "$out/trials" && sha256sum {OR-0,weaker,late16,flat1765,late1765}/{session.txt,capture.tsv,capture.f32le}) > "$out/trials.sha256"
for fixture in late16 flat1765 late1765; do
  for file in session.txt capture.tsv; do
    cmp "$out/trials/weaker/$file" "$out/trials/$fixture/$file"
  done
done
