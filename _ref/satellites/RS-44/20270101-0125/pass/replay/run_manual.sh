#!/bin/bash
set -euo pipefail
D=$(cd -- "$(dirname -- "$0")" && pwd -P)
REPO=$(cd "$D/../../.." && pwd -P)
SOURCE=${1:?Pass a completed decoded 48 kHz PCM16 recording}
START=${2:?Pass the UTC Unix time for its first sample}
[[ -f "$SOURCE" && "$START" =~ ^[0-9]+([.][0-9]+)?$ ]]
export DISPLAY=:4173
[[ ! -e /tmp/.X4173-lock && ! -e /tmp/.X11-unix/X4173 ]]
mkdir -p "$D/data/datapump/satellites-predictions" "$D/shots"
cp "$D/../2027-01-01-01_15-TLE.tle" "$D/data/datapump/satellites-predictions/"
cp "$D/../2027-01-01-01_15-OMM.kvn" "$D/data/datapump/satellites-predictions/"
: >"$D/echo.raw"
: >"$D/sent.s16"
Xvfb :4173 -screen 0 1600x950x24 -nolisten tcp -noreset >"$D/display.log" 2>&1 & disp=$!
trap 'kill "$disp" 2>/dev/null || true' EXIT
sleep .6
kill -0 "$disp"
( sleep 5; DISPLAY=:4173 python3 "$D/operate.py" 333,46 243,128 s1; cp "$D/rx.png" "$D/configured.png"; while kill -0 "$disp" 2>/dev/null; do sleep 15; import -window root -resize 1280x "$D/shots/$(date -u +%H%M%S).png" || break; done ) >"$D/snap.log" 2>&1 &
timeout 1300 bwrap --ro-bind / / --dev /dev --proc /proc --tmpfs /run --bind "$D" "$D" --chdir "$D" --unsetenv DBUS_SESSION_BUS_ADDRESS --unsetenv XDG_RUNTIME_DIR --unsetenv WAYLAND_DISPLAY --setenv DISPLAY :4173 --setenv HOME "$D" --setenv XDG_DATA_HOME "$D/data" --setenv ALSA_CONFIG_PATH "$D/alsa.conf" --setenv FAKETIME_DONT_RESET 1 --setenv FAKETIME_NO_CACHE 1 --setenv FAKETIME '-8s' --setenv LD_PRELOAD "$REPO/local-evidence/ao73-improvements/af-final/clock/usr/lib/x86_64-linux-gnu/faketime/libfaketimeMT.so.1" --setenv PCM_SOURCE "$SOURCE" --setenv PCM_START "$START" -- /bin/bash -ec 'test ! -e /dev/ttyUSB0; test ! -e /dev/snd; ulimit -f 145000; python3 pace.py "$PCM_SOURCE" "$PCM_START" >pace.log 2>&1 & exec ../../../build/dev/datapump-gui' >"$D/gui.log" 2>&1
