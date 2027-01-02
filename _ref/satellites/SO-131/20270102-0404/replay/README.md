# SO-131 recorded-pass conversion, 2 January 2027 UTC

The converter packages the original fixed web USB audio or models a
Doppler-tracking radio with the measured IF response. Both output a
native Matrix saved-pass directory. The spacecraft's actual operating
mode, web front end and IC-7100 receive response remain separate
experimental questions.

## Reproduction

Start at the repository root. In this example `S` contains the
converter, geometry, and the matching web audio and packet map. When
replaying from an archive, set `S` to that study, and adjust the path to
the original audio. Build in a scratch copy. The examples below are
10-second pre-pass checks. Use the exact site, source, time interval,
exclusive cutoff, and variant in the conversion logs for the live tests.

```sh
set -euo pipefail
S=local-evidence/so131-20270102
export SO131_WORK=local-evidence/so131-20270102/reproduction
export SO131_GEOMETRY="$S/geometry"
R="$SO131_WORK/replay"
mkdir -p "$R"
cp "$S"/replay/{build.sh,builder.patch,check_plan.cpp,check_plan.sh,prepare.sh,session.txt,tools.sha256} "$R/"
sha256sum -c "$S/replay/inputs-from-repository.sha256"
(cd "$R" && sha256sum -c tools.sha256)
bash "$R/build.sh"
bash "$R/check_plan.sh" | cmp - "$R/session.txt"
for variant in raw 0; do
    bash "$R/prepare.sh" AR "$S/central/AR-SO131-1.adpcm" 1798862805 1798862815 1798862820 "$variant"
    "$R/check_plan" "$SO131_WORK/trials/AR-$variant"
done
```

The converter reads a single uninterrupted session. The six arguments
are site, original `.adpcm` or little-endian `.s16` path, start and
end Unix times, exclusive packet receipt cutoff and `raw` or signed
RF displacement in Hz. Both 48 kHz mono formats use cumulative byte
cursors from the same-stem `.tsv`. Each job selects a new prefix with
packet receipt strictly before the cutoff and requires evidence the
recording reached that cutoff. Allow at least one second of source
context before and after tracked intervals. The converter rejects a
changed dial or existing destination. Each successful job publishes
`trials/SITE-VARIANT` atomically. Record stdout for prefix hashes,
packet timing, source frames and IF bounds.

The sample origin is the first percentile of packet receipt seconds
minus decoded duration. S16LE cursors count two bytes per sample.
ADPCM accounts for the eight-byte header per 1,009-byte reset block.
Packet p99–p01 measures spread. Absolute latency, web AGC, source
bandwidth, remote clock drift and undetected remote losses are unknown.
No fitted date, sample clock, trim or frequency correction is applied.

## Public receiver settings

The recorded manifest comes from the native Auto planner for SO-131,
catalog 101101. The checker calls `matrix_channel`, `satellite_audio_hz`
and `pass_receive_plans` linked to the local GUI libraries. It compares
the saved recording with the independently reconstructed profiles from
`saved_public_pass`. Both profiles use the narrow direct-FSK grid,
with `so131_narrow=1`, `fm_compact=0`, public UTC, FEC channel 0,
zero epoch, 1,650 Hz audio center and 145,923,350 Hz RF shift from
the 145,925,000 Hz uplink. No expected time slot, text or measured
residual enters the receiver.

| Order | Looks | Copies | Blind depth | Word seconds |
| ---: | ---: | ---: | ---: | ---: |
| 0 | 10 | 4 | 2 | 20.48 |
| 1 | 2 | 6 | 5 | 6.144 |

The nominal downlink is 436,888,000 Hz. The fixed receiver dial is
436,876,000 Hz USB. Column 3 of the local orbit supplies predicted RF.
The qualified end is column 9 of the matching site's `fresh.csv` row.
Ordinary `matrix_if_plan` supplies the ±3,000 Hz window, −500 Hz prior,
1,000 Hz half-span and zero extra orbit uncertainty for this reference.
The raw capture preserves the PCM with predicted USB centers. A numeric
variant uses the tracked IF model with a moving rounded dial and a 12 kHz
digital center. The shift is applied before the filter and excluded from
the receiver's tuning. Zero is the nominal tracked variant. The Cedar
Park HF response is only a proxy for UHF. Modeling cannot restore parts of
a signal already outside the web receiver's passband.

## Pre-pass evidence

The AR example reproduced 479,999 samples starting at source frame
330,165. Both manifests matched the two native public profiles. The raw
center ranged from 22,040 to 22,092 Hz. Only the −3,000 Hz source probe
was within the guarded test limits at all three check times. All three
gain errors were smaller than 0.0025 dB. Positive source offsets are
unverified in that interval. The modeled dial made 53 predicted writes,
keeping the IF center within 0.5 Hz of 12 kHz. The raw single-calendar,
raw Auto and tracked Auto harness smoke checks found no DATA and no gaps.
This checks pre-pass transport and initialization. Signal recovery and
sensitivity depend on the later live trial.

`builder.patch` applies with zero fuzz to the archived RS-44 builder,
preserving the shared native ADPCM decoder and tracked projection.
The planner check links existing development libraries and leaves them
unchanged. Keep the input recordings, packet maps, orbits, conversion
limits and public manifest. The local binaries, scratch copy and expanded
trial PCM can be regenerated.
