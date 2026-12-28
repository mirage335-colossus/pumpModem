#!/bin/sh
# Compile decoder_threshold.cpp against the libraries already built in
# build/dev, reading that directory only. Run from the repository root.
# usage: build_harness.sh <output directory outside the repository>
set -e
out=$(cd "$1" && pwd); root=$(pwd)
src=$root/_ref/interference_distortion-matrixModem/Opus-5.6/measurements/decoder_threshold.cpp
cd "$root/build/dev"
flags=$(ninja -t commands test_satellite_link | grep "test_satellite_link.cpp.o" | grep -oE -- '-(I|D|isystem )[^ ]+' | tr '\n' ' ')
link=$(ninja -t commands test_satellite_link | tail -1 | sed -E "s/^: && //; s/ && :\$//; s#CMakeFiles/test_satellite_link.dir/tests/test_satellite_link.cpp.o#$out/decoder_threshold.o#; s#CMakeFiles/test_satellite_link.dir/tests/satellite_fixture_elements.cpp.o##; s#-o test_satellite_link#-o $out/decoder_threshold#; s#-Wl,--dependency-file=[^ ]*##")
eval "g++ -O2 $flags -std=gnu++20 -c '$src' -o '$out/decoder_threshold.o'"
eval "$link"
