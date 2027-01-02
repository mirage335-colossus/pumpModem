# ISS FM saved-pass conversion, 2 January 2027 UTC

The [native converter patch](builder.patch) packages a fixed-dial web USB
recording for saved-pass reception. A second option models a Doppler-tracking
IC-7100 IF. Both use the same original samples, packet-derived UTC and
public orbit. There is no call sign, expected text, fitted frequency or
learned reception time in the converter or the [Auto manifest](session.txt).

## Reproduce from the repository root

Set `S` to the study directory that holds the archived replay tools,
geometry and recordings. Adjust the source path to its archive location.
The scratch copy uses the original RS-44 builder and the earlier SO-131
patch and packet wrapper. Patches apply without fuzzy matching. The
plan checker needs the existing native development libraries and headers.
Leave each archive unchanged and start with a fresh output directory.

```bash
set -euo pipefail
S=local-evidence/iss-20270102
export ISS_WORK=$(mktemp -d local-evidence/iss-reproduction.XXXXXXXX)
export ISS_GEOMETRY="$S/geometry"
R="$ISS_WORK/replay"
mkdir "$R"
cp "$S"/replay/{build.sh,builder.patch,plan.patch,check_plan.sh,prepare.sh,prepare.patch,check_inputs.sh,session.txt,tools.sha256} "$R/"
sha256sum -c "$S/replay/inputs-from-repository.sha256"
(cd "$R" && sha256sum -c tools.sha256)
bash "$R/build.sh"
bash "$R/check_plan.sh" | cmp - "$R/session.txt"
bash "$R/check_inputs.sh"
for variant in raw 0; do
    bash "$R/prepare.sh" Ntx "$S/central/Ntx-ISS-1.adpcm" 1798863790 1798863800 1798863810 "$variant"
    "$R/check_plan" "$ISS_WORK/trials/Ntx-$variant"
done
```

For live-trial reproduction, use the site, original .adpcm or .s16
path, UTC start, UTC end, exclusive packet receipt cutoff and variant
reported on the first line of the conversion log. Use a separate output
root for each time range. `raw` preserves normalized web PCM. A number
in Hz applies a deliberate RF shift before the modeled IF response,
without telling the receiver about it. Zero models nominal tracking.
Each run writes `trials/SITE-VARIANT` once. Retain the logged hashes of
the selected source prefix, packet map, local orbit and generated files.

## Physical and timing assumptions

The input is a single session of 48 kHz mono USB audio. The converter
reads the fixed dial from each .tsv row, admitting 437,788,000 and
437,798,000 Hz. The same-stem packet map contains receipt milliseconds,
cumulative byte cursor and dial Hz. Each chosen receipt precedes the
cutoff and an additional receipt proves the stream reached that cutoff.
Supply at least one second of source context on each side for filtering.
One signed little-endian PCM sample occupies two bytes. ADPCM gives two
samples per encoded data byte after each 8-byte header in a 1,009-byte
block. The first percentile of receipt time minus decoded duration
sets the clock origin. P99 minus P01 describes receipt spread. Absolute
transport delay, sampling drift, missing remote audio and AGC remain
unknown. The process applies zero fitted clock and frequency offsets.

The local orbit's second column gives the Doppler-shifted 437,800,000 Hz
FM carrier. Its third column, checked against the second, adds 900 Hz
for the upper sideband. This follows the production −750 Hz translation
and 1,650 Hz Matrix reference. The corresponding site row in
[fresh.csv](../geometry/fresh.csv) supplies the qualified local pass
end. An excerpt ending earlier leaves that boundary in the future.

The production ISS IF plan with zero added orbit allowance supplies
a ±2,500 Hz search with zero prior and 500 Hz occupied half-span.
The GUI can widen the radius up to 6,000 Hz for prediction uncertainty.
For example, the [5-mile estimate](../geometry/if_placement.csv) at Ntx
gives ±2,609 and ±2,651 Hz at the two reservation endpoints. Modeling
uses the narrower baseline. The modeled IF follows a whole-Hz dial from
the public tuner with piecewise-linear orbital interpolation. It uses
a Cedar Park HF response measurement as a proxy for UHF. The original
90–23,000 Hz USB passband still limits available information. Modeled
tracking cannot restore an out-of-band source. Simulated dial updates
and synthetic filter probes do not measure CI-V execution or RF output.

## Native public profiles and controls

The [plan checker](plan.patch) links the normal GUI libraries, calls
`matrix_channel`, `satellite_audio_hz` and `pass_receive_plans` for
catalog 25544 with fill-pass enabled, and compares each reloaded
`saved_public_pass` profile against that planner. Both use compact FM,
public UTC, FEC 0, a 145,990,000 Hz uplink and 145,988,350 Hz RF shift.

| Auto order | Waveform | Looks | Copies | Blind depth | Word length |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | 6 | 2 | 20 | 5 | 20.48 s |
| 1 | 5 | 1 | 5 | 5 | 5.12 s |

The [raw](prepass-raw.log) and [tracking](prepass-0.log) pre-pass runs
used identical Ntx frames [4,313,445, 4,793,444) and matched both public
profiles. Ntx was below the horizon. The fixed USB center was 22,627 to
22,643 Hz, too close to the passband edge to test every offset. Only
the −2,500 Hz probe met the converter's internal test limits. Modeled
tracking kept the center within 0.50 Hz of 12 kHz at segment starts.

[Separate input checks](controls.log) used artificial silence at the
437,798,000 Hz dial with a synthetic packet map. They rejected a changed
dial and an unsupported dial. Both ±2,000 Hz shifts tested nine internal
filter probes each, with maximum absolute response error below 0.006 dB.
These controls test conversion, placement and metadata. A live decoding
or sensitivity claim needs independent evidence from received signals.
Keep the archived recordings, packet maps, geometry, original controls,
public manifest, conversion parameters and results. Scratch binaries
and expanded captures can be regenerated after validation.
