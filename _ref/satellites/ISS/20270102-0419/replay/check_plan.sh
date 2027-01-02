#!/usr/bin/env bash
# Reuse SO-131's native library link line in a private scratch directory.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
base=_ref/satellites/SO-131/20270102-0404/replay
tmp=$(mktemp -d "$here/.plan.XXXXXXXX")
trap 'rm -f -- "$tmp"/{check_plan,check_plan.cpp,check_plan.sh}; rmdir -- "$tmp"' EXIT
patch -s --fuzz=0 -o "$tmp/check_plan.cpp" "$base/check_plan.cpp" < "$here/plan.patch"
cp "$base/check_plan.sh" "$tmp/"
bash "$tmp/check_plan.sh" "$@"
mv -fT "$tmp/check_plan" "$here/check_plan"
