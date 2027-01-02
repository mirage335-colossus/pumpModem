#!/usr/bin/env bash
# Offline only. From the repo root, supply a new scratch directory.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
dec=$PWD/_ref/satellite/Astra-6.3/measurements/ao73-power-sweep-20261228
jan=$here/../20270102-1043
scratch=$(realpath -m -- "${1:?new scratch directory}")
mkdir "$scratch"
export TMPDIR="$scratch"

for study in "$dec" "$jan" "$jan/margins"; do
    (cd "$study" && sha256sum -c --quiet SHA256SUMS)
done
zstd -dc "$dec/captures/FW-wide-1.s16.zst" > "$scratch/FW.s16"
(cd "$scratch" && echo '572e80dc3acbe5e5dab4cd6231d739f03a3b8645084f98b53d2433e6148dfed1  FW.s16' | sha256sum -c -)
patch --batch --fuzz=0 -s -o "$scratch/measure.cpp" "$dec/comparison/data-snr.cpp" < "$here/dec28-fw.patch"

# Use KD5OH instead of Loveland. Split the 40 points per 8 visits into
# 5 per visit, keeping the native budget, dates and evaluation instants.
grep -Fq $'KD5OH\t32.74884\t-105.9776\t1234\t' "$jan/web/west/station-data.tsv"
sed -e 's/lv{40.42,-105.06,1518}/lv{32.74884,-105.9776,1234}/' \
    -e 's/"LV"/"NM"/g' -e 's/subdivisions = 40;/subdivisions = 5;/' \
    -e 's@word/28;@word/224;@' -e 's/bin < 28;/bin < 224;/' \
    "$jan/margins/planner/forecast.cpp" > "$scratch/forecast.cpp"
grep -Fq 'lv{32.74884,-105.9776,1234}' "$scratch/forecast.cpp"
(
    cd build/dev
    read -ra libs <<<"$(ninja -t commands test_satellite_live | tail -1 | sed -E 's/^.* -o test_satellite_live +//;s/ +&&.*$//')"
    c++ CMakeFiles/datapump_audio_native.dir/src/{audio,audio_policy,audio_entropy,audio_entropy_process}.cpp.o \
        -std=c++20 -O3 -I../../include -I../../src -I../../tests "$scratch/measure.cpp" \
        -o "$scratch/measure" "${libs[@]}" -l:libasound.so.2 -l:libfftw3f.so.3
    read -ra libs <<<"$(ninja -t commands test_satellite_link | tail -1 | sed -E 's/^.* -o test_satellite_link +//;s/ +&&.*$//')"
    c++ -std=c++20 -O2 -ffp-contract=off -fno-fast-math -I../../include -I../../src/gui \
        -I../../src/gui/matrix "$scratch/forecast.cpp" -o "$scratch/forecast" "${libs[@]}"
)
(
    cd "$dec/comparison"
    "$scratch/measure" NM "$scratch/nm-tones.csv" > "$scratch/nm-snr.csv"
    cmp data-snr.csv "$scratch/nm-snr.csv"
    cmp data-tones.csv "$scratch/nm-tones.csv"
    "$scratch/measure" FW "$scratch/fw-tones.csv" "$scratch/FW.s16" > "$scratch/fw-snr.csv"
    cmp "$here/fw-tones.csv" "$scratch/fw-tones.csv"
    cmp "$here/fw-snr.csv" "$scratch/fw-snr.csv"
)
"$scratch/forecast" "$jan/orbit/39444-OMM.kvn" "$scratch/bins.tsv" > "$scratch/forecast.tsv"
cmp "$scratch/bins.tsv" "$here/model-visits.tsv"
python3 -B "$here/jan2.py" "$scratch/bins.tsv" > "$scratch/matched.tsv"
cmp "$scratch/matched.tsv" "$here/matched.tsv"
echo "December native controls, Fort Worth tone measurements and January matched observations verified."
