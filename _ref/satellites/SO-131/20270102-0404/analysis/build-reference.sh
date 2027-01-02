#!/usr/bin/env bash
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
out=${SO131_OUT:-"$PWD/local-evidence/so131-20270102/regenerated"}
mkdir -p "$out/work"
(
 cd build/dev
 libs=$(ninja -t commands test_satellite_transfer | tail -1 | sed -E 's/^.* -o test_satellite_transfer +//;s/ +&&.*$//')
 c++ -std=c++20 -O2 -pipe -I../../include -I../../src -I../../tests "$here/reference.cpp" -o "$out/work/reference" $libs -l:libasound.so.2 -l:libfftw3f.so.3 -pthread
)
c++ -std=c++20 -O2 -Wall -Wextra -Itests "$here/measure.cpp" -l:libfftw3f.so.3 -o "$out/work/measure"
"$out/work/reference" 1798862948.353823 "$out/work/alphabet.tsv" > "$out/tones.tsv"
