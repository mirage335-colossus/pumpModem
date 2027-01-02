#!/usr/bin/env bash
set -euo pipefail
here="$(cd -- "$(dirname -- "$0")" && pwd)"
case "${JO97_ALL:-0}" in
  0) mode=--jo97 ;;
  1) mode=--jo97-auto ;;
  *) echo 'JO97_ALL must be 0 or 1' >&2; exit 2 ;;
esac
if [[ $# != 7 ]]; then
  echo "usage: [JO97_ALL=1] bash $0 FIXTURE_DIR MIXER_HZ UTC_SHIFT_S NOISE_RMS word|none ORDINAL PAYLOAD" >&2
  exit 2
fi
exec "$here/test_matrix_capture_replay_jo97" "$mode" "$@"
