#!/usr/bin/env bash
# Only use the archived early VA files. The original study probe assumes
# the exact packet table shape, little-endian float32 PCM and section sizes.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
cd -- "${1:?supply the early trials directory}"
sha256sum -c "$here/inputs.sha256" >&2
clang-repl-19 <<CPP | sed '/^$/d'
#include "$here/phase.cpp"
compare("VA-0",0);
compare("VA-5350",5350);
compare("VA--1620",-1620);
CPP
