#!/usr/bin/env bash
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
export TMPDIR="$here"
c++ -std=c++20 -O3 -Wall -Wextra -ffp-contract=off -fno-math-errno -Iinclude "$here/project.cpp" -o "$here/project"
