#!/usr/bin/env bash
# Stage original web-radio files for the offline study. Destination must be new.
set -euo pipefail
export LC_ALL=C
here=$(cd -- "$(dirname -- "$0")" && pwd)
dest=${1:?usage: restore.sh NEW_WEB_DIRECTORY}
mkdir -- "$dest"
for region in central east west; do
    mkdir -- "$dest/$region"
    for item in "$here/$region/"*; do
        case "$item" in
            *.s16.00) cat -- "${item%.00}".[0-9][0-9] > "$dest/$region/$(basename -- "${item%.00}")" ;;
            *.s16.[0-9][0-9]) continue ;;
            *) cp -- "$item" "$dest/$region/" ;;
        esac
    done
done
(cd -- "$dest" && sha256sum --check --strict "$here/recordings.sha256")
python3 "$here/inventory.py" "$dest" | cmp - "$here/packets.tsv"
