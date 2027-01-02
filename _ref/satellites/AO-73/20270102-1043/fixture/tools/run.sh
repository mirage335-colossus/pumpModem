#!/usr/bin/env bash
# From repository root with this directory copied to scratch and tools built.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
base=$(dirname -- "$here")
site=${1:?site}
variant=${2:?raw or displacement in Hz}
export AO73_WORK=${AO73_WORK:-"$base/live"}
web=${AO73_WEB:-"$base/web"}
[[ $site =~ ^[A-Za-z0-9_-]+$ ]]
[[ $variant = raw || $variant =~ ^[+-]?[0-9]+(\.[0-9]+)?$ ]]
read -r tag source start end cutoff < <(awk -v site="$site" 'NR>1 && $1==site{print}' "$base/slices.tsv")
[[ $tag = "$site" ]]
mkdir -p "$AO73_WORK/receipts"
name=$site-$variant
test ! -e "$AO73_WORK/trials/$name"
{
    bash "$here/prepare.sh" "$site" "$web/$source" "$start" "$end" "$cutoff" "$variant"
    check=("$AO73_WORK/trials/$name")
    if [[ $variant = raw ]]; then check+=("$web/$source"); fi
    "$here/check_plan" "${check[@]}"
} 2>&1 | tee "$AO73_WORK/receipts/$name.log"
