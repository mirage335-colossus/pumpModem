#!/usr/bin/env bash
# Arguments: built probe, held-out alignment prefix, output file.
set -euo pipefail
if (($# != 3)); then
  echo 'usage: bash run.sh SCRATCH/paired-aperture PREFIX OUTPUT' >&2
  exit 2
fi
probe=$(realpath -e -- "$1")
prefix=$(realpath -m -- "$2")
out=$3
r=_ref/satellites/AO-73/20270102-1043
source=${AO73_APERTURE_SOURCE:-local-evidence/ao73-margin/replay/live/trials/FW-raw}
source=$(realpath -e -- "$source")
mkdir -p "$(dirname -- "$out")"
printf 'source=%s\nprefix=%s\n' "$source" "$prefix" > "$out"
"$probe" "$source" "$source" "$prefix" 0 >> "$out"
python3 - "$out" <<'PY'
import re, sys
lines=open(sys.argv[1]).read().splitlines()
base=[re.search(r"^raw whole (?:20|48)hz windows=(\d+) ", x) for x in lines]
base=[int(m.group(1)) for m in base if m]
width=[re.search(r"^raw width_sweep side=\S+ width_hz=\d+ windows=(\d+) ", x) for x in lines]
width=[int(m.group(1)) for m in width if m]
if len(base)!=2 or len(width)!=16 or len(set(base+width))!=1 or width[0]<1000:
    raise SystemExit("incomplete or mismatched baseline/width rows in probe output")
PY
