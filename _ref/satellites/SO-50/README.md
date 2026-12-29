# SO-50 field recordings and maintenance checks

The Cedar Park IC-7100 sent **three 20.480 s Matrix words** on 29 December
2026. All three returned through the repeater. Independent OpenWebRX
recordings let us check reception offline. Only the third return retained
the entire wanted tone grid in Arkansas. Replaying that burst at different
start times measures the receiver's behavior on **one transmission**.

[Current operating guide](../../../docs/matrix-satellite.md#matrix-fm-repeater-experiment) ·
[Scheduled access and reception tests](../../../docs/validation.md#so-50-scheduled-access-and-recorded-reception) ·
[Current scheduler results](../../../docs/validation.md#so-50-automatic-sensitivity)

## What happened on the air

Times below are UTC. The public amateur key, FEC 0 and text `ab3pi`
gave word 1004. Each pass has its own A and B labels. The dated reports
include the orbital elements, station clock checks, radio settings,
Doppler dials, waterfall methods and individual receiver decisions.

| Pass and evidence | DATA start | Observation and regression use |
|---|---|---|
| [16:29 A](20261229-1629/README.md) · [waterfalls](20261229-1629/so50-both-bursts.png) | 16:33:45.472 | The Arkansas USB filter retained 8 of 16 positions at the fitted carrier. Guided replay recovered ordinal 878204114. |
| [16:29 B](20261229-1629/README.md#waterfall-measurements) · [decisions](20261229-1629/receipts.txt) | 16:36:35.456 | Arkansas retained 11 of 16 positions. Guided replay recovered 878204197. New York showed a sequence match without a complete decode. |
| [18:07 A](20261229-1807/README.md) · [waterfall](20261229-1807/so50-return.png) | 18:13:46.112 | Arkansas retained all 640 placements. A fade and crossing interference exposed sensitivity to where replay began. Use this for automatic acquisition and closure. |
| [18:07 B](20261229-1807/README.md#observed-radio-operation) · [radio trace](20261229-1807/radio.txt) | Cancelled before 18:16:15.616 | Activation stopped after 0.898 s amid downlink activity. No DATA was keyed. Both sites provide a negative control. |

## Lessons for changes to the modem

* **Preserve the activation sequence.** The operator keyed the first
  pass's 74.4 Hz setup manually. The second pass's controller confirmed
  2.058 s of PTT for A, returned to RX, then keyed FM-D with 67.0 Hz
  throughout DATA. Preserve this separation, cancellation and the final
  return to RX when changing [scheduled access](../../../docs/validation.md#so-50-scheduled-access-and-recorded-reception).
  The [carrier measurements](20261229-1807/access.txt) cannot establish
  a cold start, timer reset or transmitted CTCSS deviation. The original
  controller exercised native scheduling outside the GUI queue.
* **Keep the low side of the downlink.** The first Arkansas dial was
  2.5 kHz below prediction. Guided fits of −3265.625 and −3093.750 Hz
  explained the missing positions. A 5 kHz allowance preserved all
  positions on the next pass. These offsets contain site and timing
  errors. Keep the [WideIF search](../../../docs/matrix-satellite.md#automatic-matrix-reception)
  from −7500 to +5500 Hz relative to Doppler-corrected 436.795 MHz.
  A wider software search cannot recreate filtered RF. The 16:29
  recordings preserve the unresolved test of unaided acquisition with
  a clipped sideband. Keep fitted offsets and tone tables out of blind
  acquisition.
* **Vary the capture start.** The [original two-calendar run](20261229-1807/receipts.txt)
  passed at 24 s lead and missed at 2.5 and 86.112 s. Block alignment
  moved the tracker during interference. Check all three leads and
  the continuous capture after changing steering, filtering or scheduling.
  A strong second in the [tone detail](20261229-1807/so50-tones.png)
  matched 32/32 placements. The full burst matched 443/640 by the same
  peak test. The latter includes fading, the relay and the recorder.
* **Separate detector scores from link margin.** The [original study](20261229-1807/sensitivity/README.md)
  estimated 2.93 dB reserve for the 20.480 s field word. The
  [four-schedule planner](../../../docs/validation.md#so-50-automatic-sensitivity)
  predicted 13.2774 dB by starting 28.672 s later and using 147.456 s
  of DATA. It admitted 19 of 29 shared passes at 13 dB in the reference
  week. Only the 20.480 s waveform was transmitted on these passes.
  Check the entire reservation and alternative UTC openings. Preserve
  [five scored quiet slots](../../../docs/matrix-satellite.md#so-50-sensitivity-and-airtime)
  after DATA even when they extend past the pass.

## Recorded inputs

The [16:29 manifest](20261229-1629/recordings/SHA256SUMS) and
[18:07 manifest](20261229-1807/recordings/SHA256SUMS) contain the
original field hashes for the files in each `recordings/` directory.
The adjacent `local-sha256.txt` inventories also name historical local
builds and working files. Only the two `SHA256SUMS` manifests are
intended for verification in a fresh checkout.

* `so50-AR-*` is NG5P in Sherwood, Arkansas. `so50-NY-*` is W2NDG in
  Highland, New York. Each 48 ksample/s USB audio stream pairs the
  original OpenWebRX `.adpcm` with its same-stem packet `.tsv`. The
  [native reader](../../../tests/matrix_field_capture.hpp) handles SYNC
  blocks. The timeline gives UTC **arrival**, cumulative byte count,
  commanded USB dial in Hz, elevation and codec. Arrival includes network
  delay. The [replay](../../../tests/test_so50_replay.cpp) estimates the
  origin from the first percentile of arrival minus elapsed sample time.
* Each site's `*.orbit.tsv` gives one-second predictions at Unix UTC
  seconds. CP is the transmitter at Cedar Park. Interpolate the receiving
  site's `rx_Hz` and use the actual packet dial history. The orbit table's
  `usb_dial_Hz` need not match the recorder's dial. Use the dated KVN
  for reproducing this geometry only.
* `A.s16` and `B.s16` are DATA reference audio for the transmitted
  openings, mono signed 16-bit little-endian PCM at 48 ksample/s.
  Each `*.tones.tsv` lists 640 scheduled placements, Unix start times,
  durations, position indices and offsets in Hz above the carrier.
  These references exclude the separate activation and identification.
  They describe intended excitation and cannot measure the RF output.
* The [local WideIF log](20261229-1807/recordings/ifwatch.log) and
  `cp-IF.s16` cover 19.484 s of receive-only monitoring **before** A
  on the second pass. This is real 12 kHz IF at the same PCM format.
  The headerless `cp-IF.tsv` gives Unix seconds and dial Hz at retunes.
  The 65 s check ended with an audio cancellation of unknown cause.
  Keep this separate from the remote return projected to IF in replay.

## Offline verification

Run from the repository root with the [development build](../../../docs/building.md#shared-and-matrix-checks)
configured and single-precision FFTW available. No radio, network,
credentials or ignored experiment directory is needed.

```sh
(
    set -e
    field=_ref/satellites/SO-50
    for pass in 20261229-1629 20261229-1807; do
        (cd "$field/$pass/recordings" && sha256sum -c SHA256SUMS)
    done
    cmake --build build/dev --target test_so50_replay test_satellite_transfer
    pass="$field/20261229-1807"
    dir="$pass/recordings"
    ar="$dir/so50-AR-2026-12-29T18-09-21-454Z-a1"
    ny="$dir/so50-NY-2026-12-29T18-14-34-969Z-a1"
    build/dev/test_so50_replay "$ar" "$dir/AR.orbit.tsv" 24
    build/dev/test_so50_replay "$ar" "$dir/AR.orbit.tsv" B
    build/dev/test_so50_replay "$ny" "$dir/NY.orbit.tsv" B
    build/dev/test_satellite_transfer --so50-week "$pass/SO-50.kvn"
)
```

Expect one word at ordinal 878207044, five quiet observations including
completion at 878207094, and zero input gaps. Both B runs must yield
zero DATA and zero completions. For the full recording, changed callback
sizes and false UTC controls, use the [extended replay](../../../docs/matrix-satellite.md#checking-the-wide-receiver).
The executable uses the **18:07** UTC openings. The 16:29 results in
the first report used a separate guided analysis. Its original commands
document the method and require the historical working files.
