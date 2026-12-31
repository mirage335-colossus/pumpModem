#!/bin/bash
set -eu
cd "$(dirname "$0")"
gcc -Wall -Wextra -O2 -fPIC -DPIC -shared -Isysroot/usr/include ao73cut.c -l:libasound.so.2 -o libasound_module_pcm_ao73cut.so
gcc -Wall -Wextra -O2 -Isysroot/usr/include preflight.c -l:libasound.so.2 -o preflight
echo "pcm_type.ao73cut { lib \"$PWD/libasound_module_pcm_ao73cut.so\" }" > type.conf
(echo 'pcm.rx73 { type null }'; cat type.conf; echo 'pcm.ao73test { type ao73cut }') > test.conf
(cat type.conf; sed 's/type plug/type ao73cut/;/slave { pcm "rx73"/d' ../automatic/alsa.conf) > alsa.conf
