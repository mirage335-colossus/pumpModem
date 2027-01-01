#!/bin/bash
set -euo pipefail
D=$PWD
test -p replay.pcm
test ! -e /tmp/.X4173-lock
test ! -e /tmp/.X11-unix/X4173
export DISPLAY=:4173
: >slave.txt
: >dial.tsv
: >civ.log
: >echo.raw
: >sent.s16
/tmp/rs44-test-rig >rig.log 2>&1 & rig=$!
Xvfb :4173 -screen 0 1600x950x24 -nolisten tcp -noreset >display.log 2>&1 & disp=$!
trap 'kill "$disp" "$rig" 2>/dev/null || true' EXIT
sleep .6
kill -0 "$disp" "$rig"
slave=$(cat slave.txt)
[[ "$slave" =~ ^/dev/pts/[0-9]+$ && -c "$slave" ]]
test "$(head -1 rig.log)" = "$slave"
mkdir -p shots
( sleep 4; python3 operate.py 333,46 243,128 s1 660,225 s1; cp rx.png configured.png
  for i in $(seq 1 87); do
    sleep 10; kill -0 "$disp" || break
    import -window root -resize 1280x "shots/$(date -u +%H%M%S).png" || break
    n=$(stat -c%s echo.raw)
    echo "$(date -u +%T) $n $(stat -c%s sent.s16)"
  done ) >snap.log 2>&1 &
fake="$D/../../ao73-improvements/af-final/clock/usr/lib/x86_64-linux-gnu/faketime/libfaketimeMT.so.1"
source_id="$1"
[[ "$source_id" =~ ^(NM2|LV|WV|NY)-RS44-[1-9]$ ]]
timeout 615 bwrap --ro-bind / / --dev /dev --dev-bind "$slave" /dev/ttyUSB99 --ro-bind "$D/../../ao73-20261231-1107/automatic/sys/class" /sys/class --proc /proc --unshare-net --tmpfs /run --bind "$D" "$D" --chdir "$D" --unsetenv DBUS_SESSION_BUS_ADDRESS --unsetenv XDG_RUNTIME_DIR --unsetenv WAYLAND_DISPLAY --setenv DISPLAY :4173 --setenv HOME "$D" --setenv XDG_DATA_HOME "$D/data" --setenv ALSA_CONFIG_PATH "$D/alsa.conf" --setenv FAKETIME_DONT_RESET 1 --setenv FAKETIME_NO_CACHE 1 --setenv FAKETIME '@2026-12-31 19:29:35 x2' --setenv LD_PRELOAD "$fake" --setenv SOURCE "$source_id" -- /bin/bash -ec 'test ! -e /dev/ttyUSB0; test ! -e /dev/snd; test -c /dev/ttyUSB99; date -u; ulimit -f 160000; /tmp/rs44-pinned "../$SOURCE" 1798768070 >pace.log 2>&1 & exec ../../../build/dev/datapump-gui' >gui.log 2>&1
