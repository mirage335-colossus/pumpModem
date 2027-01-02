# December 29 recording and replay evidence

The [combined pass report](../README.md) originally listed local paths and
nine reference hashes. The [inventory](../captures/inventory.tsv) now
accounts for all 11 web-radio recordings in that investigation, including
the brief Highland startup and the Fort Worth beacon channel. The six
AO-73 streams contain 280,680,287 source bytes with 82,799 packet rows.
The five subsequent SONATE-2 streams bring the combined totals to
398,135,005 bytes and 142,341 rows. A stream is a recording session.
Several came from the same location.

## Which evidence to use

* [Capture formats and restore instructions](../captures/README.md)
  accompany the audio, packet arrivals, S-meter readings and site orbits.
  The `.monitor` files here include the tuning history and failed requests.
  [NY-AO](NY-AO.monitor) failed its initial profile check. The later
  [NY-2m connection](NY-2m.monitor) produced the short NY-AO recording.
  NY2 and NY3 are separate narrow and wide Highland sessions. A header-only
  frame table means no waterfall frames were retained. Only the early
  [NY stream](NY-AO-1.frames.tsv) has a nonempty FFT payload.
* [Geometry](geometry.log), [orbit input](newest.kvn), [plan](validated-plan.txt),
  `clock-*`, `tx-*`, `band-*` and [pass monitoring](pass-watch.log) preserve
  station timing, actual playback and meter indications. [39444.kvn](39444.kvn)
  followed by [59112.kvn](59112.kvn) reproduces the raw CelesTrak log
  byte for byte. The transmitter
  logs include a separately identified terrestrial test. [The original
  operator notes](operator-plan.txt) refer to the then-current scratch
  layout. Use the procedure below for the retained files.
* The five `search-*` directories contain **17** projected 8 ksample/s
  complex float clips, timing logs and 1,024-word rankings. Baseline clips
  span 24 s. Calls span 28 s except the [short North Texas clip](search-1798538204.160/NTX.log)
  at 16.4294 s. Later North Texas attempts lack usable input. Empty
  intervals are never filled. The capture prefixes are important because
  appending late packets can change the estimated starting UTC.
* `cw-*`, `beacon-*` and `rank-*` retain the Morse, beacon and DATA
  diagnostics. The two beacon grids each carry 360 little-endian records
  of UTC and center error (two doubles), then 1,101 single-precision
  local power ratios from the squared spectrum. The pre-rise line makes
  a peak alone inconclusive. [The fixed-window logs](fixed-report.log),
  [center search](wide/staircase-final.log), [noise trials](margin/) and
  [three-stream replay](mix/report.log) include successful and negative
  outcomes. [The comparison table](../../../../../satellites/AO-73/downlink-analysis/dec29-ranks.tsv)
  joins the ranks to each site's opening geometry.
* The [SONATE-2 archive](../../../../../satellites/SONATE-2/20261229-1016/)
  contains the original Highland IF and packet map, gateway response
  `sn-AB3PI.json` and both live station files. [The remaining meter
  record](NY-SNif-1.smeter.tsv) is here. [Cycle measurements](cycle-results.csv),
  [off-band controls](sn-burst-offband-check.csv), [frame checks](final-aprs.log),
  [prefix observations](prefix-coherence.csv), [gate trials](gates.csv)
  and [holdout trials](holdout.csv) preserve the measurements behind
  the [field report](../README.md#sonate-2) and [short-reply analysis](../short-pages.md).
  [The contemporary digest list](end-digests.txt) names the second gateway
  snapshot as `sn-AB3PI-after.json`. It matched the first byte for byte.

## Verification from the repository

Use Python 3.11 or later, zstd, GNU patch and g++ with C++20 support.
From the repository root run the following offline. The verifier creates
and removes a private temporary subdirectory inside the given parent.

```sh
pass=_ref/satellite/Astra-6.3/measurements/ao73-sonate2-20261229
(cd "$pass" && sha256sum -c --quiet SHA256SUMS)
mkdir -p local-evidence
python3 -B "$pass/evidence/verify.py" local-evidence
```

[verify.py](verify.py) restores the original bytes, checks the maps and
all nine original reference digests, and uses a [small archived difference](dec29-projection.patch)
against the [existing native projector](../../../calculations/to108-20261229/offline/source/project.cpp)
with the [identical audio reader](../../../../../satellites/AO-73/20261231-1107/pass/spectrum/audio.hpp).
It verifies the reconstructed source hash before compiling it. Each
projection uses that session's original packet prefix, logged dial changes
with 115 ms latency, estimated epoch and Doppler. It starts 5 s before
the nominal opening with a fixed +2,200 Hz offset. The last North Texas
packet lacked a dial value. Retaining its 3,000 audio samples while omitting
it from the three-field timing fit recovers the full 16.4294 s clip. All
17 timing records and projection byte comparisons passed on x86-64 Linux
with GCC 14.2. Different floating-point libraries may change exact bytes.

## Separate native decoder check

The retained December executable was rerun locally against the archived
clips for the two successful Highland openings, at the original common
time adjustment per opening. All six outputs matched the `mix` logs
byte for byte. The two NY3 inputs each delivered word 1004, five quiet
slots and complete `ab3pi`. The other four admitted no DATA. All six
reported zero input gaps.

| Opening UTC | Replay start, Unix seconds | Highland wide | Highland narrow | Fort Worth |
|---|---:|---|---|---|
| 09:58:31.680 | 1798538306.780 | [Complete](mix/1798538311.680-NY3.log) | [Miss](mix/1798538311.680-NY2.log) | [Miss](mix/1798538311.680-FW.log) |
| 10:00:00.768 | 1798538396.001 | [Complete](mix/1798538400.768-NY3.log) | [Miss](mix/1798538400.768-NY2.log) | [Miss](mix/1798538400.768-FW.log) |

Historical command arguments were `B CLIP REPLAY_START 28 0`. The offline
replay executable SHA-256 was
`1fdddbccc1bd243378fd0c8af02cadf71855a41477c348b2feb4448eb0271093`.
The independent archive verifier ends at the complex samples. It requires
no historical executable. The six decoder receipts describe the historical
native path, without requalifying the current GUI. The time adjustments
came from Highland wide and need not be optimal at other sites. See the
[receive-path comparison](../../../../../satellites/AO-73/downlink-analysis/README.md)
for why these diagnostics are kept separate from paired SNR in dB.
