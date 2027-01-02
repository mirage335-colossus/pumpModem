#!/usr/bin/env bash
# Unpack only the four sites used by this study's saved-pass controls.
set -euo pipefail
src=${1:?path to archived web}
dst=${2:?fresh output directory}
mkdir "$dst"
mkdir "$dst"/{texas,central,west}
cat "$src"/texas/AO73FW-1.s16.0[01] > "$dst"/texas/AO73FW-1.s16
cp "$src"/texas/AO73FW-1.tsv "$src"/texas/AO73Dallas-1.{adpcm,tsv} "$dst"/texas/
cat "$src"/central/MB-AO73-1.s16.0[01] > "$dst"/central/MB-AO73-1.s16
cp "$src"/central/MB-AO73-1.tsv "$dst"/central/
cp "$src"/west/LV-AO73-1.{adpcm,tsv} "$dst"/west/
