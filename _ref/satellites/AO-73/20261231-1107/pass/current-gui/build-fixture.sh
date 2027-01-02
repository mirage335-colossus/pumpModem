#!/usr/bin/env bash
set -euo pipefail
if [[ $# != 1 ]]; then echo 'Usage: bash build-fixture.sh FRESH_OUTPUT_DIRECTORY' >&2; exit 2; fi
script_dir=$(cd -- "$(dirname -- "$0")" && pwd)
root=$(git -C "$script_dir/../../../../../.." rev-parse --show-toplevel)
archive="$root/_ref/satellites/AO-73/20261231-1107"
for source in \
  _ref/satellites/AO-73/20261231-1107/remote/AO73FW-01.s16 \
  _ref/satellites/AO-73/20261231-1107/remote/AO73FW-01.tsv \
  _ref/satellites/AO-73/20261231-1107/pass/FW39444.orbit.tsv \
  _ref/satellites/AO-73/20261231-1107/pass/station-gui/2026-12-31-11_07-OMM.kvn; do
  git -C "$root" ls-files --error-unmatch "$source" >/dev/null
done
output=$1
[[ $output = /* ]] || output="$root/$output"
if [[ -e "$output/full" || -e "$output/truncated" ]]; then
  echo 'Fixture outputs already exist. Choose a fresh output directory.' >&2
  exit 2
fi
mkdir -p "$output"
tmp=$(mktemp -d "$output/.build.XXXXXXXX")
trap 'rm -rf -- "$tmp"' EXIT
export TMPDIR="$tmp"
mkdir -p "$tmp/local-evidence/ao73-live-20261231-1108" \
  "$tmp/local-evidence/ao73-20261231-1107/replay"
cp "$archive/remote/AO73FW-01.s16" "$tmp/local-evidence/ao73-live-20261231-1108/"
cp "$archive/remote/AO73FW-01.tsv" "$tmp/local-evidence/ao73-live-20261231-1108/"
cp "$archive/pass/station-gui/2026-12-31-11_07-OMM.kvn" \
  "$tmp/local-evidence/ao73-20261231-1107/AMSAT-GP.kvn"
cp "$archive/pass/FW39444.orbit.tsv" \
  "$tmp/local-evidence/ao73-20261231-1107/FW39444.orbit.tsv"
replay_iq="$tmp/local-evidence/ao73-20261231-1107/replay/FW.iq"

# Compile the archived native projector into scratch using its recorded target
# link dependencies. It reads only the staged versioned archive files above.
cd "$tmp"
read -ra libs <<< "$(awk '/^build test_matrix_satellite_recordings:/{p=1} p&&/^  LINK_LIBRARIES =/{sub(/^  LINK_LIBRARIES = /,"");print;exit}' "$root/build/dev/build.ninja")"
for i in "${!libs[@]}"; do
  if [[ ${libs[i]} != -* && ${libs[i]} != /* ]]; then libs[i]="$root/build/dev/${libs[i]}"; fi
done
g++ -std=c++20 -DNDEBUG -O2 -fno-fast-math -ffp-contract=off -pthread \
  -I"$root/include" -I"$root/src" -I"$root/tests" "$archive/pass/replay/replay.cpp" \
  -o "$tmp/replay" "$root"/build/dev/CMakeFiles/datapump_audio_native.dir/src/*.o \
  -Wl,--start-group "${libs[@]}" -Wl,--end-group -l:libasound.so.2 -l:libfftw3f.so.3
(cd "$tmp" && ./replay project 1798715515 487.727 FW)
expected=$(awk '{print $1}' "$archive/pass/replay/full-fw-sha256.txt")
actual=$(sha256sum "$replay_iq" | awk '{print $1}')
[[ $actual == "$expected" ]] || { echo 'Regenerated AO-73 full IQ SHA-256 differs' >&2; exit 1; }

# Recreate the actual 48 kHz mono stream used in the documented desktop test.
g++ -std=c++20 -O2 "$archive/pass/desktop-replay/demod.cpp" \
  -l:libsamplerate.so.0 -o "$tmp/demod"
"$tmp/demod" "$replay_iq"

# Reuse the exact native test target's archive link set. Compile C++ only.
python3 - "$root" "$script_dir/make_fixture.cpp" "$tmp/make_fixture" <<'PY'
import shlex
import subprocess
import sys

root, source, executable = sys.argv[1:]
lines = subprocess.check_output(
    ["ninja", "-t", "commands", "test_matrix_pass_recording"],
    cwd=f"{root}/build/dev", text=True).splitlines()
command = shlex.split(lines[-1].split("&& ", 1)[1].rsplit(" && :", 1)[0])
output_index = command.index("-o")
archives = command[output_index + 2:]
archives = [arg if arg.startswith("-") or arg.startswith("/")
            else f"{root}/build/dev/{arg}" for arg in archives]
flags = [command[0]] + [arg for arg in command[1:output_index]
                          if not arg.endswith(".o") and
                          not arg.startswith("-Wl,--dependency-file=")]
subprocess.run(flags + ["-std=c++20", f"-I{root}/include", f"-I{root}/src", f"-I{root}/tests",
                        source, "-o", executable] + archives,
               cwd=executable.rsplit('/',1)[0], check=True)
PY
"$tmp/make_fixture" "$tmp/receiver.s16" "$output/full" full
"$tmp/make_fixture" "$tmp/receiver.s16" "$output/truncated" truncated

for fixture in full truncated; do
  tail -1 "$output/$fixture/events.tsv" | grep -F 'missing_blocks=0 missing_samples=0'
  test "$(wc -c < "$output/$fixture/capture.f32le")" -gt 0
done
