#!/usr/bin/env bash
# Run at repository root after replay/build.sh. Set ISS_WORK for fresh products.
set -euo pipefail
study=$(cd -- "$(dirname -- "$0")" && pwd)
base="${ISS_WORK:-local-evidence/iss-20270102}"
src="${ISS_WEB:-$study/web}"
site=${1:?site}
variant=${2:?raw or offset}
read -r short file start end cut < <(awk -v s="$site" '$1==s {print}' "$study/slices.txt")
[[ "$short" == "$site" ]]
mkdir -p "$base/receipts"
exec > >(tee "$base/receipts/$site-$variant.log") 2>&1
"$study/replay/prepare.sh" "$site" "$src/$file" "$start" "$end" "$cut" "$variant"
if [ -x "$study/replay/check_plan" ]; then
    "$study/replay/check_plan" "$base/trials/$site-$variant"
fi
