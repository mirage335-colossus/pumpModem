#!/usr/bin/env bash
# From the repository root. Run the original, unchanged JO-97 converter
# in a private working directory with a flat 0 dB IF response at every knot.
set -euo pipefail
here=$(cd -- "$(dirname -- "$0")" && pwd)
study=$(cd -- "${1:-"$here/.."}" && pwd)
audio=$(realpath -- "${2:-$study/east/JO97-20270102-VA-1.adpcm}")
response=_ref/interference_distortion-matrixModem/measurements/cedar-park-hf-20261229/if/IF-response.csv
window=${3:-early}
case "$window" in
  early)
    end=1798862179
    cutoff=1798862188
    audio_hash=855d9a7659de452b8573eaebc76be1553d80795259186de86a10718329a21857
    map_hash=6565aad5da18e4becd8ebfb854385b3187bcc6e89faee56cee5a38735ebfd51f
    capture_hash=5c6eac234d2346c93b6aa29eb834f021f6598f54586df66fb3616dca942577f0
    ;;
  full)
    end=1798862408
    cutoff=1798862418
    audio_hash=5a6d994e46877c33d7db8eb2351918867f8b3c01b798f4e1eae8eb3a1c6b10ce
    map_hash=389e738459d9e175db00f15fda1533afaa3983c0dd064d27790820a63ed65073
    capture_hash=cd99dc4670a1909f2bf5da92ee1096658f1c8bfe89e1afebd39f5d1e9aa7abd5
    ;;
  *) echo "Expected early or full" >&2; exit 2 ;;
esac
JO97_GEOMETRY=$(realpath -- "${JO97_GEOMETRY:-$study/geometry}")
JO97_WORK=$(mktemp -d "$here/.flat.XXXXXXXX")
export JO97_WORK JO97_GEOMETRY
trap 'rm -rf -- "$JO97_WORK"' EXIT
mkdir -p "$JO97_WORK/$(dirname "$response")"
awk -F, 'NR==1 {print; next} {print $1 ",0,0,0,0,0"}' "$response" > "$JO97_WORK/$response"
(cd "$study" && sha256sum replay/build_raw_live replay/prepare.sh harness/check.sh harness/test_matrix_capture_replay_jo97)
printf 'flat response SHA-256  '
(cd "$JO97_WORK" && sha256sum "$response")
(cd "$JO97_WORK" && nice -n 19 bash "$study/replay/prepare.sh" VA "$audio" 1798861840 "$end" "$cutoff" 0) | tee "$JO97_WORK/receipt"
# Both input prefix and saved public timing must match the earlier measured trial.
grep -Fx "$audio_hash source.adpcm" "$JO97_WORK/receipt" >/dev/null
grep -Fx "$map_hash source.tsv" "$JO97_WORK/receipt" >/dev/null
grep -Fx 'f06a217d2cc6621191d4998dd26ba4238bb285965da9c5f2a28015017513149b source.orbit' "$JO97_WORK/receipt" >/dev/null
fixture="$JO97_WORK/trials/VA-0"
(cd "$fixture" && sha256sum -c - <<HASH
be80441e1b08ecf5bcfd353852806924d0cfba496b2351ba9908a751ee7d44e4  session.txt
$capture_hash  capture.tsv
HASH
)
# Optional export for the separate ordinary desktop test. Require the
# same full-length projection as the original paired native replay.
if [[ -n "${JO97_FLAT_EXPORT:-}" ]]; then
    [[ $window = full && ! -e $JO97_FLAT_EXPORT ]] || exit 2
    (cd "$fixture" && sha256sum -c - <<'HASH'
d2bb3f261cd3be3bf6e6809d04c3611c8bf2de4cc746562d8710a7627b874292  capture.f32le
HASH
    )
    mv -T -- "$fixture" "$JO97_FLAT_EXPORT"
    echo "exported $JO97_FLAT_EXPORT"
    exit 0
fi
echo "trial=VA-flat source=$window/VA-0 expectation=word full_auto=0 shift=0 utc_shift=0 noise=0"
status=0
JO97_ALL=0 nice -n 19 bash "$study/harness/check.sh" "$fixture" 0 0 0 word 878350546 1004 || status=$?
echo "exit=$status"
exit "$status"
