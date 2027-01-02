# SO-50 four-calendar receiver results

The [native table](trials.tsv) records the detector statistics, expected
and emitted addresses and values, physical and GUI completion, clock
control, input digests and work counters. Each log begins with the fixture
hashes and the four profiles checked against the production planner.
[Build and reproduction](../harness/harness.md) use only recorded audio.
The captured transmissions were made on **29 December 2026 UTC**.
These tests exercise current reception. The original controller operated
outside the desktop transmit queue.

## The 18:07 pass

One Arkansas return at **18:13:46.112 UTC** yielded the expected address
**878207044** and public text **`ab3pi`**, ten-bit value 1004. The
following four quiet receipts and fifth scored closing observation ended
at **878207094**. The native receiver and GUI message history both
completed it without a gap, partial status or pass-end substitution.
The input starts 24 s before DATA. Each positive below reuses this one
transmission.

| Trial | Peak or DATA score | Observation |
|---|---:|---|
| [Original Arkansas audio](AR-1807A-raw.log) | 11.07568 | Exact, complete |
| [Doppler-tracked projection](AR-1807A-0.log) | 11.01247 | Exact, complete |
| [Tracked, common gain 1/8](AR24-n0.log) | 11.01247 | Exact, complete |
| [Nominal +1 dB noise](AR24-n1.log) | 9.83923 | Exact, complete |
| [Nominal +3 dB noise](AR24-n3.log) | 6.62947 | No DATA or closure |
| [Tracked with UTC shifted +60 s](AR-1807A-0-UTC60.log) | 6.14367 | No DATA or closure |
| [Cancelled B, original Arkansas audio](AR-1807B-raw.log) | 5.80773 | No DATA or closure |

These scores have a **9.01508** cutoff and carry no dB units. The
[matched-input measurements](../analysis/README.md) compare the same
112.5 Hz upper-sideband aperture and tone positions across the 1/8-gain
series. With seed 27607 the clean, +1 and +3 dB nominal floor settings
gave whole-word excess over neighboring background of **+5.97, +5.37
and +4.02 dB**. The first 448 of 640 holds gave **+9.64, +8.65 and
+6.65 dB**. Background interference and fading later in the word reduce
the measured change over the whole interval. The receiver retained
correct reception at one added-noise level and lost acquisition at the
next tested level. One seed, one capture lead and one return cannot
calibrate an absolute RF threshold or a general usable link margin.

The UTC control replayed the same tracked PCM, capture map and manifest as the passing unshifted trial. Only the timestamp and tuning segment dates passed to the receiver moved by 60 s. The real B control covers the [cancelled opening](../../20261229-1807/README.md#observed-radio-operation)
scheduled for 18:16:15.616 UTC. Access activity preceded cancellation,
but no DATA was keyed. The scout reported support during this control.
A scout indication does not establish DATA.

## Earlier partial-band recordings

The [16:29 field study](../../20261229-1629/README.md) recovered two
Arkansas words with fitted carrier corrections. Here the unassisted GUI
receiver path uses only the public orbit and recorded dial history.
The earlier Arkansas USB dial followed approximately 2.5 kHz below
prediction, versus about 5 kHz for the later pass. The low-frequency
edge removed part of the analog return. Additional software search
cannot restore filtered audio. These are positive **challenges** even
where a miss was plausible. A failure to recover the expected word
is retained as exit 1 after scoring.

| Trial | Expected address | Maximum / cutoff | Observed |
|---|---:|---:|---|
| [Arkansas A](AR-1629A-raw.log) | 878204114 | 5.97674 / 9.01508 | No DATA or closure |
| [Arkansas B](AR-1629B-raw.log) | 878204197 | 8.95677 / 9.01508 | No DATA or closure |
| [New York B](NY-1629B-raw.log) | 878204197 | 5.92274 / 9.01508 | No DATA or closure |

Arkansas B came close to cutoff. A subthreshold maximum does not
identify the putative word or address. The New York B historical
sequence match used a known-pattern comparison. Current blind
replay emitted no corresponding word. The [measurement masks](../analysis/summary.tsv)
retain which tone centers and background apertures survived each
recording's bandwidth.

The [consistency audit](verification.txt) checked all three regenerated
file hashes for each of ten runs, the public bank and any emitted
addresses, payloads and closure sequence. The four complete recoveries
refer to one transmission. The three negative controls emitted no
DATA. The three partial-band positive challenges failed after receiver
processing. No wrong words, wrong addresses, input gaps or manufactured
quiet were observed. The three misses cannot tell us whether a given
downlink was too weak, too distorted or truncated by the receiver filter.
