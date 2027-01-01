#!/bin/bash
# Replay a saved public capture in the ordinary executable on a private desktop.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
repo=$(git -C "$here" rev-parse --show-toplevel)
capture=$(realpath -e -- "${1:?Pass the capture.tsv to replay}")
test "$(basename -- "$capture")" = capture.tsv
test -x "$repo/build/dev/datapump-gui"
display=${RS44_REPLAY_DISPLAY:-:4262}
[[ "$display" =~ ^:[0-9]+$ ]]
number=${display#:}
test ! -e "/tmp/.X$number-lock"
test ! -e "/tmp/.X11-unix/X$number"
mkdir -p "$repo/local-evidence"
work=$(mktemp -d "$repo/local-evidence/rs44-desktop.XXXXXX")
mkdir -p "$work/home" "$work/data"
sha256sum "$repo/build/dev/datapump-gui" "$capture" >"$work/inputs.sha256"
Xvfb "$display" -screen 0 1600x1000x24 -nolisten tcp -noreset >"$work/display.log" 2>&1 &
display_pid=$!
gui_pid=
trap 'test -z "$gui_pid" || kill "$gui_pid" 2>/dev/null || true; kill "$display_pid" 2>/dev/null || true' EXIT
sleep 1
kill -0 "$display_pid"
bwrap --die-with-parent --ro-bind / / --dev /dev --proc /proc --unshare-net --tmpfs /run \
  --bind "$work" "$work" --chdir "$repo" \
  --unsetenv DBUS_SESSION_BUS_ADDRESS --unsetenv XDG_RUNTIME_DIR --unsetenv WAYLAND_DISPLAY \
  --setenv DISPLAY "$display" --setenv HOME "$work/home" \
  --setenv XDG_DATA_HOME "$work/data" \
  --setenv OMP_NUM_THREADS 1 --setenv OPENBLAS_NUM_THREADS 1 \
  -- "$repo/build/dev/datapump-gui" >"$work/gui.log" 2>&1 &
gui_pid=$!
sleep 2
kill -0 "$display_pid" "$gui_pid"
DISPLAY="$display" python3 "$here/operate.py" \
  332,45 254,127 sleep:3 727,45 sleep:.5 354,819 sleep:1 \
  "type:$capture" key:Return sleep:3 "shot:$work/opened.png"
printf 'Replay desktop %s\nEvidence directory %s\n' "$display" "$work"
printf 'Capture a later result with DISPLAY=%q import -window root %q\n' "$display" "$work/result.png"
wait "$gui_pid"
