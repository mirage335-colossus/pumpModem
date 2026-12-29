# 96-byte field result at Cedar Park, 29 December 2026

**The live receiver verified the protected `ab3pi` page across two
SONATE-2 passes.** It kept 25 observed bytes from the earlier
[length experiment](../lengths/README.md) and acquired 31 new repair
bytes. The 29th new byte completed the page at opportunity 81, around
22:57:40 UTC (4:57:40 PM CST). Neither pass alone supplied the 54
required positions. The public message retained its original 11:44:48
UTC timestamp and remained unsigned, read-only and ineligible for export.

## Station and timing

The operator reported a less favorable site than usual and drove around
during the pass to maintain replies. Other Cedar Park locations have
worked better in the operator's experience. The stationary reference
point in the [prediction and plan](README.md) served only for predicting
the pass and Doppler. There was no route log. These data cannot isolate
the effect of site, motion, antenna pattern, interference or elevation.
The observed fraction is specific to this route and pass.

SatNOGS still reported the same elements at 22:43:39 UTC. The five
independent clock offsets at 22:43:28 were +2.8 to +16.1 ms. The OS
reported synchronized time. The IC-7100 enumerated again after the
operator restarted the car. The station selected the expected serial
and USB audio pair at 22:51:27. The unkeyed checks returned FM-D,
RF 255/255 on the automatically selected 50 W VHF profile, USB MOD 44
and paired playback −12 dB on both channels. Listening began at
22:51:30. The radio stopped and the original −23 dB playback settings
were restored at 22:58:43.540 UTC. The station process exited normally
and the run was closed. No external measurement established delivered
power, RF deviation, antenna efficiency or effective radiated power.

All 96 scheduled calls returned successfully with 108.256 s of prepared
audio. There were no skipped slots. The software pre-key callbacks
lagged the assigned boundaries by 0.027–1.055 ms, median 0.542 ms.
The return calls occurred 1.255–1.259 s later. These timings describe
software events on the station clock. Absolute UTC uncertainty and
the hardware's RF timing are separate.

## What the receiver recovered

The [slot table](slots.csv) uses zero-based slot indices. It contains
transmitted references for **subsequent comparison only**. During
reception, contiguous local audio and its timestamps were processed
against the fixed public schedule, using neither actual transmission
events nor received headers or lengths. The receiver scored all 96
opportunities. Every strong decision agreed with its independently
checked protected byte. No other local first choice matched.

| Zero-based slots | Scheduled keys UTC | Strong matches |
|---|---|---:|
| 0–21 | 22:52:18–22:53:42 | 0/22 |
| 22–40 | 22:53:46–22:54:58 | 13/19 |
| 41–63 | 22:55:02–22:56:30 | 0/23 |
| 64–82 | 22:56:34–22:57:46 | 18/19 |
| 83–95 | 22:57:50–22:58:38 | 0/13 |

The two groups and the 23-slot gap are descriptions after observation.
Do not turn the middle gap into an elevation cutoff. The full-field
decision starts were 1.50013–1.50480 s after the scheduled boundary,
median 1.50201 s. The common tone correction was −14 Hz at the median
and ranged from −14.5 to −14 Hz. This is a post-FM audio measurement.
The largest measured local detector time was 91.3 ms. The narrow timing
range supports coherent integration across 639 ms in this particular
setup. It cannot establish the physical multipath delay spread.

The strong and reliability-ranked decoders both first verified with
the earlier evidence at slot 80. The native offline receiver used
only the 48 ksample/s recording, sample times, gap markers and public
calendar for acquisition. It reproduced all 96 winning bytes, matched
the same 31 strong values and recovered the exact text, timestamp
and trust attributes. The whole-recording timing fit verified the same
page. The local control used overlapping excerpts of 33.003 seconds
of continuous pre-pass audio. It had no strong matches and no page.

The earlier inputs were checked against the 25 nonempty original
observations from window zero in [the earlier diversity table](../lengths/diversity.csv).
With those frozen inputs and the 31 new strong observations, dropping
any two new bytes still verified the same unsigned page in all 465
pairs. Dropping the first three left 53 positions and no page.
Rotating the new coordinates by one, selecting the wrong channel,
or withholding the earlier observations also prevented verification.
These are deterministic checks on the same evidence.

## Noise added to the recording

For each scheduled slot, average consecutive groups of four local samples
within a contiguous receive segment. Use the available recording from
one second after the public key boundary through at most 2.34 s.
Let P be the mean square of that 12 ksample/s window, including signal,
interference and noise. Add independent real white noise with variance
P × (10^(D/10) − 1), resetting the generator for each slot to the
trial seed plus 10,000 times the slot index. Reacquire time, tone and
the byte without its reference. The earlier 25 observations stay fixed.
The trial seeds were 731, 557 and 991. The 10 and 11 dB points were
added after bracketing the change with 9 and 12 dB.

| Expected rise in total window power D | Strong continuation | Ranked continuation | Ranked after offline fit |
|---|---:|---:|---:|
| 6 dB | 3/3 | 3/3 | 3/3 |
| 9 dB | 0/3 | 3/3 | 3/3 |
| 10 dB | 0/3 | 1/3 | 1/3 |
| 11 dB | 0/3 | 0/3 | 0/3 |
| 12 dB | 0/3 | 0/3 | 0/3 |

This measures resilience to noise added **after FM demodulation** in a
particular recorded pass. It does not measure a 9 dB RF margin or an
absolute C/N₀. Noise-only slots can guess the expected value by chance.
Only integrity-verified pages count. None of these trials verified a
page without the earlier positions.

## What the other receivers saw

[SpaceAPRS](https://spaceaprs.com/sonate-2/packets) reported one new
AB3PI relay, ID 64849 at 22:54:44.928 UTC through DP0SNX* and W0JW-6,
with 96 information-field characters. The time is consistent with
slot 36, a local match. The independent watcher retained gateway
metadata only. There were 38 successful polls and three transient
network failures. No further report appeared by the last response
at 23:04:51 UTC. This establishes at least one public relay and gives
no denominator for the spacecraft's acceptance rate.

Highland NY, Fort Worth and Muenster each supplied wide IF and narrow
FM streams. West Virginia timed out. Network interruptions cut off
the main streams around 22:53–22:54 and the restarted receivers got
audio around 22:58. One very short Highland connection during the gap
had especially uncertain timing. The six restarted clients closed at
23:00 UTC. Editing the active launch script produced a shell EOF
error on exit. The individual stop logs confirm closure. The current
script passes a syntax check.

The [first analysis](streams.csv) used the cursor-rate fits. Fort Worth's
first in-pass IF fit exceeded the 3% limit, so that episode was unavailable
in both the discriminator and synchronous projections. The
[second analysis](alt_streams.csv) used nominal sample rates and the
10th percentile of callback time minus sample time, less 180 ms,
to reduce the effect of stalls. It covered that episode too. Count
reconnections and projections from the same receiver as one site.

Either timing method provided candidate windows for only 29 distinct
slots. The nominal fit covered 0–16, 51–52 and 86–95. The first fit put
the uncertain middle pair at 53–54. **Neither covered any of the 31
strong local receptions.** One alternate New York FM candidate in
slot 6 coincided with the expected byte among many false admissions.
It lacked corroboration and did not survive the site combination.
The web-only combiner produced no correct winning bytes and no page.
Including the web paths added spurious strong decisions. The combined
strong path then failed and the ranked path still verified at count
81 using the earlier observations. There was no demonstrated diversity
gain on this pass. Retain the local branch independently.

The tables use `covered` for nonzero detector outputs. For merged
and refined rows this can be smaller than physical coverage because
the selection or fit can abstain. `strong` and `ranked` count admissions.
Verification columns report the first one-based count, or zero for
none. For `refit-` rows a nonzero entry is retrospective, even if an
earlier subset suffices after the fit. `web` combines the original IF
and FM paths, `side` the synchronous paths, and `allweb` both groups.
`fused` and `every` add the IC-7100 to `web` and `allweb` respectively.

## Scope and reproducibility

The native test and research harness used application base
`a9eca01d59bd99f498d3c34f93833c5c9c6d2ef7` with the experimental
sources in [the trial description](README.md). All 24 Tunnel tests
passed in the final Linux Release build. The [hashes](inputs.sha256)
are relative to `local-evidence/sonate96-20261229/` and identify the
sources, binaries at test time, clocks and original inputs. The
test-only receiver and one-pass station harness leave the application's
automatic choices unchanged.

The [versioned recordings](../../../../../satellites/SONATE-2/README.md)
and their own [manifest](../../../../../satellites/SONATE-2/SHA256SUMS)
allow the [native regression](../../../../../../tests/test_tunnel_sonate_recording.cpp)
to replay the local continuation from a checkout. It freezes the
earlier 25 decisions and reacquires all 96 new positions. With this
additional test the Tunnel group passed 25/25. The historical input
hashes above also identify unversioned station binaries and remote
outage recordings. They are provenance for the original experiment.

Keep the working copies of local PCM, timing and gap records, earlier coordinates,
protected record and measurement sources while verifying acquisition
in a native scheduled implementation. Retain the original remote
recordings and cursor maps until the transport clock and outage
analysis has been reproduced or superseded. Retire the matching local
artifacts when those questions close. Generated projections and temporary
probe builds can be removed after checking the tables. The research
record and its compact observations remain.
