#!/usr/bin/env bash
# Reuse the archived packet selection wrapper, with the ISS dial and geometry checks.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
base=_ref/satellites/SO-131/20270102-0404/replay/prepare.sh
script=$(mktemp "$here/.prepare.XXXXXXXX")
trap 'rm -f -- "$script"' EXIT
patch -s --fuzz=0 -o "$script" "$base" < "$here/prepare.patch"
bash "$script" "$@"
