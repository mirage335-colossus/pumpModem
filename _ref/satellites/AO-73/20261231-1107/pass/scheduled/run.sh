#!/bin/bash
set -eu
D=$PWD
test -p replay.pcm
test ! -e /tmp/.X282-lock
: >slave.txt
: >dial.tsv
: >civ.log
./rig >rig.log 2>&1 & rig=$!
Xvfb :282 -screen 0 1600x950x24 -nolisten tcp -noreset >display.log 2>&1 & disp=$!
trap 'kill "$disp" "$rig" 2>/dev/null || true' EXIT
sleep .4
kill -0 "$disp" "$rig"
slave=$(cat slave.txt)
[[ "$slave" =~ ^/dev/pts/[0-9]+$ && -c "$slave" ]]
test "$(head -1 rig.log)" = "$slave"
mv sys/class/tty/ttyUSB99 sys/class/tty/standby
(sleep 5; DISPLAY=:282 python3 operate.py 333,46 243,128 s0.5 784,45 s0.5 1199,787 kDown kDown kDown kDown kDown kDown kDown kDown kDown kDown kDown kDown kDown kDown kDown kDown kReturn s0.5; cp rx.png configured.png; mv sys/class/tty/standby sys/class/tty/ttyUSB99) &
: >echo.raw
bash snap.sh >snapshots.log 2>snapshots.err &
timeout 289 bwrap --ro-bind / / --dev /dev --dev-bind "$slave" /dev/ttyUSB99 --ro-bind "$D/sys/class" /sys/class --proc /proc --unshare-net --tmpfs /run --bind "$D" "$D" --chdir "$D" --unsetenv DBUS_SESSION_BUS_ADDRESS --unsetenv XDG_RUNTIME_DIR --setenv DISPLAY :282 --setenv HOME "$D" --setenv XDG_DATA_HOME "$D/data" --setenv ALSA_CONFIG_PATH "$D/alsa.conf" --setenv FAKETIME_DONT_RESET 1 --setenv FAKETIME_NO_CACHE 1 --setenv FAKETIME '@2026-12-31 05:11:05 x2' --setenv LD_PRELOAD "$D/clock/usr/lib/x86_64-linux-gnu/faketime/libfaketimeMT.so.1" -- /bin/bash -ec 'test ! -e /dev/ttyUSB0; test ! -e /dev/snd; test -c /dev/ttyUSB99; date -u; ./feed >pace.log 2>&1 & exec ../../../build/dev/datapump-gui' >rerun.log 2>&1
