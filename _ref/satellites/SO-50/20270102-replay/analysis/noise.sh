#!/usr/bin/env bash
set -euo pipefail
d=$(cd "$(dirname -- "$0")" && pwd)
trials=$(realpath "${1:?path to regenerated trials}")
out=${2:?private analysis output}
mkdir -p "$out/work"
study=_ref/satellites/SO-50/20261229-1807
c++ -std=c++20 -Wall -Wextra -O2 -I"$study/sensitivity" "$d/noise.cpp" -l:libfftw3f.so.3 -o "$out/work/noise"
{
    (cd "$trials" && sha256sum AR-1807A-0/{capture.f32le,capture.tsv,session.txt})
    for rise in 0 1 3; do
        id="AR24-n$rise"
        SO50_DB="$rise" SO50_SEED=27607 "$out/work/noise" "$trials/AR-1807A-0" "$study/recordings/AR.orbit.tsv" "$trials/$id"
        for f in capture.tsv session.txt; do cmp "$trials/AR-1807A-0/$f" "$trials/$id/$f"; done
        (cd "$trials" && sha256sum "$id"/{capture.f32le,capture.tsv,session.txt})
    done
} | tee "$out/noise.txt"
