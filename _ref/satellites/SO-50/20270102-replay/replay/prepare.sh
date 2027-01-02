#!/usr/bin/env bash
set -euo pipefail
ulimit -c 0
here=$(cd -- "$(dirname -- "$0")" && pwd)
out=${TRIALS:-"$here/../trials"}
label=$1
IFS=- read -r site pass variant <<<"$label"
duration=152
case "$pass" in
  1807A) ordinal=878207044 ;;
  1807B) ordinal=878207117;duration=63 ;;
  1629A) ordinal=878204114 ;;
  1629B) ordinal=878204197 ;;
  *) exit 2 ;;
esac
[[ "$site" = AR || "$site" = NY ]]
r="_ref/satellites/SO-50/20261229-${pass%?}/recordings"
(cd "$r" && sha256sum -c --quiet SHA256SUMS)
paths=("$r"/so50-"$site"-*.adpcm)
[[ ${#paths[@]} = 1 && -s ${paths[0]} ]]
mkdir -p "$out"
out=$(cd -- "$out" && pwd)
dest="$out/$label"
[[ ! -e "$dest" ]]
tmp=$(mktemp -d "$out/.$label.XXXXXXXX")
"$here/emit" "${paths[0]%.adpcm}" "$r/$site.orbit.tsv" "$ordinal" "$duration" "$variant" "$tmp"
"$here/check_plan" >"$tmp/session.txt"
cmp "$here/session.txt" "$tmp/session.txt"
"$here/check_plan" "$tmp"
mv -T "$tmp" "$dest"
(cd "$out" && sha256sum "$label"/{session.txt,capture.tsv,capture.f32le})
