#!/usr/bin/env bash
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
project_root="$(cd ../../.. && pwd)"
exec c++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -pthread \
  -I"$project_root/include" -I"$project_root/tests" rig.cpp -o rig -lutil
