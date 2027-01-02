#!/bin/bash
# Offline ordinary-GUI replay of the JO-97 study, on a private desktop.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
repo="$here"
while test ! -f "$repo/CMakeLists.txt" || test ! -d "$repo/src/gui"; do
  test "$repo" != /
  repo=$(dirname -- "$repo")
done
experiment="$repo/local-evidence/jo97-20270102"
operator="$repo/_ref/satellites/RS-44/20270101-wideif/desktop/operate.py"
binary="$experiment/bin/datapump-gui"
capture=$(realpath -e -- "${1:?Pass a completed capture.tsv}")
label=${2:?Pass an evidence case name}
[[ "$label" =~ ^[A-Za-z0-9_-]+$ ]]
test "$(basename -- "$capture")" = capture.tsv
input=$(dirname -- "$capture")
test -s "$input/session.txt"
test -s "$input/capture.f32le"
test -x "$binary"
expected=876bbe7efe645111843e75d0dc4246f70935af4f5eeba306ebc9b82ffa68af52
actual=$(sha256sum "$binary")
test "${actual%% *}" = "$expected"
display=${JO97_REPLAY_DISPLAY:-:4370}
[[ "$display" =~ ^:[0-9]+$ ]]
number=${display#:}
test ! -e "/tmp/.X$number-lock"
test ! -e "/tmp/.X11-unix/X$number"
work=$(mktemp -d "$here/run-$label.XXXXXX")
mkdir -p "$work/home" "$work/data" "$work/config" "$work/cache"
printf '%s\n' "$display" > "$work/display.txt"
printf '%s\n' "$label" > "$work/case.txt"
sha256sum "$binary" "$capture" "$input/session.txt" "$input/capture.f32le" > "$work/inputs.sha256"
date -u +'%Y-%m-%dT%H:%M:%S.%NZ' > "$work/launch-utc.txt"
Xvfb "$display" -screen 0 1600x1000x24 -nolisten tcp -noreset > "$work/display.log" 2>&1 &
display_pid=$!
gui_pid=
finish_private_replay() {
  if test -n "$gui_pid"; then
    kill "$gui_pid" 2>/dev/null || true
    wait "$gui_pid" 2>/dev/null || true
  fi
  kill "$display_pid" 2>/dev/null || true
  wait "$display_pid" 2>/dev/null || true
}
trap finish_private_replay EXIT
printf '%s\n' "$display_pid" > "$work/display.pid"
sleep 1
kill -0 "$display_pid"
bwrap --die-with-parent --ro-bind / / --dev /dev --proc /proc --unshare-net --tmpfs /run \
  --bind "$work" "$work" --chdir "$experiment" \
  --unsetenv DBUS_SESSION_BUS_ADDRESS --unsetenv XDG_RUNTIME_DIR --unsetenv WAYLAND_DISPLAY \
  --setenv DISPLAY "$display" --setenv HOME "$work/home" \
  --setenv XDG_DATA_HOME "$work/data" --setenv XDG_CONFIG_HOME "$work/config" \
  --setenv XDG_CACHE_HOME "$work/cache" \
  --setenv OMP_NUM_THREADS 1 --setenv OPENBLAS_NUM_THREADS 1 \
  -- "$binary" > "$work/gui.log" 2>&1 &
gui_pid=$!
printf '%s\n' "$gui_pid" > "$work/gui.pid"
sleep 2
kill -0 "$display_pid" "$gui_pid"
DISPLAY="$display" python3 "$operator" \
  332,45 254,127 sleep:3 727,45 sleep:.5 354,819 sleep:1 \
  "type:$capture" key:Return sleep:3 "shot:$work/opened.png"
date -u +'%Y-%m-%dT%H:%M:%S.%NZ' > "$work/opened-utc.txt"
printf 'Private replay desktop %s\nEvidence directory %s\n' "$display" "$work"
wait "$gui_pid"
