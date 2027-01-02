#!/usr/bin/env bash
set -eu
here=$(cd "$(dirname -- "$0")" && pwd)
export ISS_WORK="$here/early"
mkdir -p "$ISS_WORK/receipts"
site=$1
web=${ISS_WEB:-$here/web}
read -r short file start end cut < <(awk -v s="$site" '$1==s {print}' "$here/slices.txt")
[[ "$short" == "$site" ]]
"$here/replay/prepare.sh" "$site" "$web/$file" "$start" 1798864390 1798864400 raw > "$ISS_WORK/receipts/$site-raw.log" 2>&1
"$here/replay/check_plan" "$ISS_WORK/trials/$site-raw" >> "$ISS_WORK/receipts/$site-raw.log"
"$here/score.sh" "$site-raw" "$site-raw" word
