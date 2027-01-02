#!/usr/bin/env bash
# Replay the previous study's transport checks with this pass's dial and UTC window.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
base=$here/../../../JO-97/20270102-0340/web/inventory.py
test "$(sha256sum "$base" | cut -d' ' -f1)" = 0b0c7a334efcb2699ede48a6d231c6c1047afbc4fefed1915786e8574f77d156
sed -e 's/1798861918208, 1798862163968/1798862948352, 1798862968832/' \
    -e 's/145859000/436876000/' "$base" | python3 - "${1:-$here}"
