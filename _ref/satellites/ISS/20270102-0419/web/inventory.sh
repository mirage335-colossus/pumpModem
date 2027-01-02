#!/usr/bin/env bash
# Reuse the JO-97 framing/packet clock checks with the actual ISS dial and DATA window.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
base=$here/../../../JO-97/20270102-0340/web/inventory.py
test "$(sha256sum "$base" | cut -d' ' -f1)" = 0b0c7a334efcb2699ede48a6d231c6c1047afbc4fefed1915786e8574f77d156
patch --silent --batch --fuzz=0 -o - "$base" < "$here/inventory.patch" | \
    python3 - "${1:-$here}" 1798864357376 1798864377856
