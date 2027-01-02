#!/usr/bin/env bash
# Run from repository root. No shared targets are built.
set -euo pipefail
D=$(cd "$(dirname -- "$0")" && pwd)
A=$PWD/_ref/satellite/Astra-6.3/measurements
W=$A/ao73-power-sweep-20261228
Q=$(realpath -m "${1:?provide a fresh empty work path}")
mkdir "$Q"
date -u
c++ --version | head -1
sha256sum build/dev/libdatapump_matrix.a build/dev/libdatapump_fft.a tests/test_matrix_satellite_recordings.cpp tests/matrix_field_capture.hpp
(cd "$W" && sha256sum analysis/margin-noise.cpp analysis/margin-morning-replay.cpp comparison/data-snr.cpp comparison/data-tones.csv comparison/data-ny-tones.csv)
(cd "$D" && sha256sum ao73-{margin.cpp,spectrum.cpp,run.sh})
export TMPDIR="$Q"
(
  cd build/dev
  read -ra libs <<<"$(ninja -t commands test_matrix_satellite_recordings | tail -1 | sed -E 's/^.* -o test_matrix_satellite_recordings +//;s/ +&&.*$//')"
  flags=(CMakeFiles/datapump_audio_native.dir/src/{audio,audio_policy,audio_entropy,audio_entropy_process}.cpp.o -std=c++20 -O3 -ffp-contract=off -I../../include -I../../src -I../../tests)
  c++ "${flags[@]}" "$D/ao73-margin.cpp" -o "$Q/field" "${libs[@]}" -l:libasound.so.2 -l:libfftw3f.so.3
  c++ "${flags[@]}" "$W/analysis/margin-morning-replay.cpp" -o "$Q/ny" "${libs[@]}" -l:libasound.so.2 -l:libfftw3f.so.3
  c++ "${flags[@]}" -I"$W/comparison" "$D/ao73-spectrum.cpp" -o "$Q/spectrum" "${libs[@]}" -l:libasound.so.2 -l:libfftw3f.so.3
  c++ -std=c++20 -O3 "$W/analysis/margin-noise.cpp" -o "$Q/noise" -l:libfftw3f.so.3
)
cd "$Q"
gzip -dc "$W/captures/NM-wide-1.packets.tsv.gz" > packets.tsv
./ny extract "$A/ao73-matrix-20261228" > NY35.cf32
echo 'e23df28373885dece3c6a659664f8868d47a392cccaf0fd7163139eda5e258d9  NY35.cf32' | sha256sum -c -
for site in NM8 NM35;do ./field extract "$site" "$W" packets.tsv > "$site.cf32";done
for site in NY35 NM8 NM35;do
  table="$W/comparison/data-tones.csv"
  case "$site" in
    NY35) levels=(1 3 6 9); table="$W/comparison/data-ny-tones.csv";;
    NM8)  levels=(1 3 6);;
    NM35) levels=(6 9 12);;
  esac
  sha256sum "$site.cf32"
  ./field score "$site" "$site.cf32"
  ./spectrum "$site" "$site.cf32" "$table"
  for loss in "${levels[@]}";do
    for seed in 39444 50003 7100;do
      ./noise "$site.cf32" "$loss" "$seed" mix.cf32
      ./field score "$site" mix.cf32
      ./spectrum "$site" mix.cf32 "$table"
    done
  done
done
