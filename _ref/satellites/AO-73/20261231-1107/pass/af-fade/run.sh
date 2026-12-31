#!/bin/bash
set -eu
D=$PWD
Xvfb :285 -screen 0 1600x950x24 -nolisten tcp -noreset >display.log 2>&1 & disp=$!
trap 'kill "$disp"' EXIT
sleep .3
kill -0 "$disp"
(sleep 5; DISPLAY=:285 python3 operate.py 333,46 243,128 s0.5 104,93 55,76 s0.5; cp rx.png configured.png) &
bash snap.sh >snapshots.log 2>snapshots.err &
timeout 178 bwrap --ro-bind / / --dev /dev --proc /proc --unshare-net --tmpfs /run --bind "$D" "$D" --chdir "$D" --unsetenv DBUS_SESSION_BUS_ADDRESS --unsetenv XDG_RUNTIME_DIR --setenv DISPLAY :285 --setenv HOME "$D" --setenv XDG_DATA_HOME "$D/data" --setenv AO73CUT_FRAMES 15840000 --setenv ALSA_CONFIG_PATH "$D/alsa.conf" --setenv FAKETIME_DONT_RESET 1 --setenv FAKETIME_NO_CACHE 1 --setenv FAKETIME '@2026-12-31 05:11:05 x3' --setenv LD_PRELOAD "$D/clock/usr/lib/x86_64-linux-gnu/faketime/libfaketimeMT.so.1" -- /bin/bash -ec 'test ! -e /dev/ttyUSB0; test ! -e /dev/snd; date -u; python3 pace.py >pace.log 2>&1 & exec ../../../build/dev/datapump-gui' >rerun.log 2>&1
