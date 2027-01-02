#!/usr/bin/env bash
# Build the tracked AO-73 held-out power probe plus this aperture extension.
set -euo pipefail
test $# = 1 || { echo "usage: bash build.sh NEW_SCRATCH_DIR" >&2; exit 2; }
work=$(realpath -m -- "$1")
test ! -e "$work"
mkdir -p "$work"
base=_ref/satellites/RS-44/20270102-0150/analysis/if-snr/paired.cpp
jo=_ref/satellites/JO-97/20270102-0340/if-snr/paired.patch
ao=_ref/satellites/AO-73/20270102-1043/trials/paired-drift.patch
self=_ref/satellites/AO-73/20270102-1043/margins/aperture/paired-aperture.patch
patch -s --batch --fuzz=0 -o "$work/jo.cpp" "$base" < "$jo"
patch -s --batch --fuzz=0 -o "$work/ao73.cpp" "$work/jo.cpp" < "$ao"
actual=$(sha256sum "$work/ao73.cpp" | awk '{print $1}')
test "$actual" = 2c132c90064a1a880d6697a1e1e504db5dbc6e0adac04ed076b3dae42f926cac
patch -s --batch --fuzz=0 -o "$work/paired-aperture.cpp" "$work/ao73.cpp" < "$self"
c++ -std=c++20 -O2 -Wall -Wextra -fno-fast-math -ffp-contract=off \
  "$work/paired-aperture.cpp" -l:libfftw3f.so.3 -o "$work/paired-aperture"
sha256sum "$work/paired-aperture.cpp" "$work/paired-aperture"
