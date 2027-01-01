#!/bin/bash
set -eu
D=$PWD
test ! -e /tmp/.X4178-lock && test ! -e /tmp/.X11-unix/X4178 || exit 1
Xvfb :4178 -screen 0 1600x950x24 -nolisten tcp -noreset >display.log 2>&1 & disp=$!
trap 'kill "$disp"' EXIT
sleep .3
kill -0 "$disp"
(sleep 5; DISPLAY=:4178 python3 operate.py 333,46 243,128 s0.5 104,93 55,76 s0.5 793,45 s0.4 378,176 s0.2 222,217 s0.5 1204,789 kDown kDown kDown kDown kDown kDown kDown kDown kDown kDown kDown kDown kDown kDown kDown kDown kDown kDown kDown kDown kReturn s1; cp rx.png configured.png) &
(export DISPLAY=:4178; for i in $(seq 1 59); do sleep 8; kill -0 "$disp" || exit 0; import -window root -resize 1280x "shots/$(date -u +%H%M%S).png" || break; done ) >snap.log 2>&1 &
(sleep 42; DISPLAY=:4178 python3 operate.py 35,819 s0.3; cp rx.png recording.png) &
timeout 500 bwrap --ro-bind / / --dev /dev --proc /proc --unshare-net --tmpfs /run --bind "$D" "$D" --chdir "$D" --unsetenv DBUS_SESSION_BUS_ADDRESS --unsetenv XDG_RUNTIME_DIR --setenv DISPLAY :4178 --setenv HOME "$D" --setenv XDG_DATA_HOME "$D/data" --setenv ALSA_CONFIG_PATH "$D/alsa.conf" --setenv FAKETIME_DONT_RESET 1 --setenv FAKETIME_NO_CACHE 1 --setenv FAKETIME '@2026-12-31 19:29:55 x2' --setenv LD_PRELOAD "$D/../../ao73-improvements/af-final/clock/usr/lib/x86_64-linux-gnu/faketime/libfaketimeMT.so.1" -- /bin/bash -ec 'test ! -e /dev/ttyUSB0; test ! -e /dev/snd; date -u; python3 pace.py >pace.log 2>&1 & exec ../../../build/dev/datapump-gui' >rerun.log 2>&1
