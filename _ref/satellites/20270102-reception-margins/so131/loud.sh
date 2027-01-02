#!/usr/bin/env bash
# The original generator caps pre-scale sigma at 1. Only extend that input
# check with fixed 1/32 output gain. The independent paired checker still
# reconstructs every sample and rejects any over-range output.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
export TMPDIR="$here/work"
src="$here/work/noise.cpp"
echo "fe4f69af5fac2dc0b5dcea3e1aa4130dac6531a977a539bdcbcaa266d9cc1137  $src" | sha256sum --quiet -c -
sed 's/rms<=0||rms>1)/rms<=0||rms>4||gain!=.03125f)/' "$src" > "$here/work/loud.cpp"
grep -qF 'rms<=0||rms>4||gain!=.03125f)' "$here/work/loud.cpp"
c++ -std=c++20 -O2 -ffp-contract=off "$here/work/loud.cpp" -o "$here/work/loud"
