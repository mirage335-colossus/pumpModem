#!/bin/bash
set -eu
D=$PWD
cd ../../../build/dev
flags=$(ninja -t commands CMakeFiles/datapump_matrix.dir/src/matrix/receiver.cpp.o | grep ' -c .*/matrix/receiver.cpp$' | tail -1 | sed -e 's|^.* /usr/bin/c++ ||' -e 's| -MD .*||')
test -n "$flags"
sed '/if (!std::isfinite(winner->score) || !(winner->score > cutoff))/i\    std::fprintf(stderr,"Terminal candidates=%zu score=%.9f cutoff=%.9f received=%llu first=%llu\\n",trial_count,winner->score,cutoff,(unsigned long long)b.received,(unsigned long long)winner->start);' ../../src/matrix/receiver.cpp | c++ $flags -include cstdio -I../../src/matrix -x c++ -c -o "$D/measure.o" -
cd "$D"
sed 's@-o "$here/pcm"@"$here/measure.o" -o "$here/measure"@' build-pcm.sh >link-measure.sh
bash link-measure.sh
./measure 290 >measured.log 2>&1
cat measured.log
