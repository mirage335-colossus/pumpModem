# Native long-duration Matrix FSK qualification

The harness feeds calibrated complex IQ into the native configured-calendar
receiver in bounded chunks. It renders the keyed transmitter with the same
native tone scheduler and passes the public ordinal to the receiver. A word
uses one ten-bit payload across consecutive physical blocks. Every physical
block has 64 tones and 32,768 samples. At the nominal HF 160 ms dwell this
gives 10.24 seconds per physical block and 3,200 complex samples per second.
The receiver acquires its guards from real simulated input, including
continue-to-receive noise and any delayed signal tail.

Complete simulation wall time includes source generation. Receiver-only time
measures the summed ingest calls on one sample stream and includes the sample
buffer, schedule construction, all apertures, word decision and calendar
commit. The independent records can run concurrently. Their timings describe
the tested load and exclude live device and application scheduling costs.

This experiment assumes that input already follows the configured calendar
and sample cadence. Its small residual aperture search cannot reconstruct
large or cumulative unknown clock drift. Helper and transmitted cover are
off. See the wider sensitivity and acquisition notes for the bearing of these
assumptions on an operational link. [Long-duration link physics](../../../_ref/algorithms-matrixModem/fsk-long-duration.md)

Use the same Release prototype build as the other receiver checks.

```sh
cmake --build /tmp/matrix-detector-ui-build --parallel
/tmp/matrix-detector-ui-build/matrix-detector-mockup --check-long-fsk-link
/tmp/matrix-detector-ui-build/matrix-detector-mockup --measure-long-fsk-link
/tmp/matrix-detector-ui-build/matrix-detector-mockup --confirm-long-fsk-link
/tmp/matrix-detector-ui-build/matrix-detector-mockup --measure-long-fsk-day
/tmp/matrix-detector-ui-build/matrix-detector-mockup --measure-long-fsk-profiles
/tmp/matrix-detector-ui-build/matrix-detector-mockup --measure-long-fsk-slow-profile
/tmp/matrix-detector-ui-build/matrix-detector-mockup --qualify-long-fsk-cutoff
```

The measurements keep one guarded sample window inside the receiver and
retain four compact receipts per record. For the diffuse covariance route,
bounded lag history retains the model-supported pairs across physical block
boundaries within the same word. It resets at the next word.

## Source and noise reference

Each record is generated once from a trial seed, independent of its chunk
divisions. Complex AWGN has unit mean power. The diffuse route uses the shared
native Gaussian ray process at absolute receive-sample times, with two
independent equal-average-power rays. It delays the second transmitted ray
using the analytic phase of the native rectangular tone within its source
dwell. A two-block transmitter cache suffices for the tested short excess
delays. Flat uses a direct constant unit-gain path. No simulated tap history,
payload, or active status is given to the receiver.

The received power in dBm equals `10 log10(P_mW) − loss_dB`. At 2 mW,
150 dB net loss and −140 dBm/Hz input noise, this yields −6.9897 dB-Hz
`C/N₀`, about −14.949 dB in a 160 ms rectangular matched tone. The IQ
amplitude is `sqrt(10^(C/N₀ / 10) / F_s)` before diffuse gains, with
`F_s = 512 / dwell_seconds`. These calibrated numbers specify a simulator
input reference. The stationary diffuse model and AWGN do not include
real-site HF noise, clock wander, or ionospheric changes over the observation.

## Smoke coverage

- Compare all native receipts, including scores, across bulk and individually
  pseudorandom chunk sizes with keyed ordinals above `2^32`. A correct word
  followed by two scored quiet words produces a single completion.
- Stop one right guard early. EOF leaves the last logical opportunity
  incomplete, after one scored absence, and produces no completion.
- Mark an explicit 37-sample gap across two constituent blocks of the same
  logical word. It scores unavailable and breaks the consecutive-absence
  count. Nonfinite IQ at the same positions produces identical receipts.
  Two further fully observed quiet words allow completion.
- Resume DATA after one scored absence. The receiver preserves the
  interior erasure and waits for two following scored absences to close.
- Drop samples in the middle of a three-block DATA word, between two
  strong DATA words. Verify exactly two retained observed constituents
  and identical raw word scores with partial admission enabled or off.
  Compare the same incomplete score with inter-block covariance disabled
  so the missing constituent cannot act as a valid phase bridge. A separate
  one-sample gap in the shared guard invalidates both overlapping windows.
  The positive-only policy can admit the impaired DATA at its explicit
  smoke cutoff. An incomplete low-score word still breaks a quiet run.
- Give a day-scale advertised word a short prefix. It retains at most one
  guarded IQ window and produces no premature word receipt.
- Use 64 centered tone positions, a 40 ms dwell, 8 Hz full diffuse width,
  and 0.125 ms excess delay.
  Change simulated receive gain by a factor of 15 across the record and
  check correct DATA, physical absence and closure through the same receiver.
  This high-signal case tests configuration and bounded stream handling.

## Long moderate HF screen

The initial 2 mW screen compares 234 and 351 physical blocks per word
(2,396.16 and 3,594.24 seconds) at fixed mean power and a stationary
0.5 Hz/1 ms equal-power diffuse path. It uses reference-normalized covariance
and all three native aperture hypotheses. Each record consumes four full
public opportunities. The DATA variant sends in the first one, then leaves
the tail and two wholly quiet words for completion. A blank record has the
same public geometry and noise process. In DATA records a clean completion
requires correct DATA, physical completion, and no extra admitted word.

The first stage uses one blank calibration record and two independent DATA
and silent holdout records per duration. This is a screen for feasibility and
failure modes. Calibrate using the greatest score across all opportunities in
the training record, with a predefined 6.5 floor, then freeze the cutoff
before evaluating either holdout partition. One independent training record
gives only a 1/2 marginal predictive false-admission bound under matched
exchangeability. The two holdouts cannot establish a rare-admission rate.
The durations share trial seeds and payloads for paired comparison. Training,
DATA, and silent seed roots are `d0bd11137ce58500`, `544c322afff86300`, and
`9fa253ef8834ad00` respectively. DATA payloads are 173 and 811.

The initial Release executable had SHA-256
`a23481629fa3d1cbc8669a6597f794d7815968eb49f2c10e04b013aa0c1035a6`.
Both calibration maxima stayed below the floor. Both DATA words recovered
correctly at both durations, with zero wrong or post-DATA admissions. Both
silent holdout pairs stayed quiet. The receiver reported no unavailable
receipt.

| Active word | Correct and clean closures | Silent admissions | DATA score range | Max simulation / receiver time per record |
| ---: | ---: | ---: | ---: | ---: |
| 2,396.16 s | 2/2 | 0/2 | 7.506–9.155 | 10.542 / 7.377 s |
| 3,594.24 s | 2/2 | 0/2 | 9.767–10.200 | 14.832 / 10.664 s |

Per-record times include four public opportunities. Two independent
holdout records ran concurrently. Max observed ingest time was 29 ms
and 18 ms respectively. The Release process peaked at 18,208 KiB RSS
across the complete two-duration screen, including the concurrent
native source and receiver states. Observable retained IQ stayed at
32,768 samples for these bulk-chunk trials. The irregular-chunk smoke
observed at most 32,850 within the configured 32,896-sample guarded
window.

The separate 60-minute confirmation uses the same model, full aperture
search, 6.5 cutoff floor, and four-opportunity format. It uses seven new
calibration records, six silent holdouts and six DATA records. The seed
roots are `36b517a29ed92e00`, `608c47a16ced5300`, and `b8a9730d65ef1a00`
in that order. The calibration rank gives a 1/8 marginal matched-record
null exceedance bound under exchangeability. DATA words are 173, 811, 47,
632, 901 and 371. These observations stay disjoint from the initial screen.

The independent confirmation used Release executable SHA-256
`e8a54f8d3ae32222be3d52948f22da06c4c5bfbc4469c428d0cf7ac9790df838`.
The cutoff stayed at 6.5. The receiver found the correct raw candidate
in all six DATA records. It admitted and cleanly closed five, with one
absence and zero wrong or post-DATA admissions. The DATA score range was
5.387–10.947. There were 0/6 silent admissions and zero unavailable
receipts. Calibration, silence, and DATA took 37.61, 26.03, and 31.93 s
respectively with up to three independent workers. The longest record
took 16.206 s with 11.293 s of receiver ingest and a 25 ms max ingest
call. Peak native RSS was 17,908 KiB. The 0/6 silent result has an exact
one-sided 95% binomial upper bound of about 39% per matched record.

## Day-length cold diffuse screen

The deeper screen uses 2 mW, 180 dB net loss and −160 dBm/Hz receive noise
on a 0.1 Hz/0.5 ms diffuse path. It assumes an independently disciplined
calendar and scores the nominal aperture. The configured word has 8,438
physical blocks, or 86,405.12 seconds of transmit time in a DATA record.
Four complete opportunities per record require 345,620.48 seconds of
input plus real sample guards. The covariance cutoff is fixed at 6.5
before any DATA, with one blank holdout and one DATA record. The seed
roots are `0e9d5875664ee600` and `731a6d8549e5cc00` respectively. The
screen demonstrates one specified case with an unusually cold receive
noise density and a quiet model. One blank provides very little information
about a rare false-admission rate.

The frozen day run used the same Release binary as the 60-minute
confirmation. Its DATA word recovered and completed, with raw covariance
score **9.352413** at the prespecified 6.5 cutoff. The independent blank
record admitted no word. There were zero wrong, post-DATA or unavailable
receipts in the DATA run. At this geometry, two scored absence words take
approximately 48 additional hours after the active word. The four-opportunity
record also observes two wholly quiet windows after the possible delayed
tail. Each run used actual native IQ generation and ingest through every
opportunity.

| Record | Complete simulation wall time | Public opportunity time |
| --- | ---: | ---: |
| Blank | 334.42 s | 345,620.48 s |
| DATA plus trailing opportunities | 403.831 s | 345,620.48 s |

The maximum receiver-only ingest time per record was 294.625 s, with a
27 ms longest measured ingest call. Peak native RSS reached 18,156 KiB
with the blank and DATA records running concurrently. Observable retained
IQ per stream stayed at 32,768 samples. Other local qualification passes
shared the host for part of this interval. These measurements establish
bounded native service and one cold diffuse decode in the configured
stationary model. The one blank and one DATA draw give limited recovery
and false-admission confidence. The −160 dBm/Hz input condition matters
directly to the result. [Physical sensitivity bounds](../../../_ref/algorithms-matrixModem/fsk-long-duration.md)

## Timing and band configurations at wider spread

The two 20 Hz/0.5 ms arms use the same 2 mW and 135.5 dB net loss in
−140 dBm/Hz noise. Both give +7.510 dB-Hz input `C/N₀`, 102.4 s active
airtime, a nominal 1,600 Hz tone grid, and the same three native aperture
hypotheses. The 160 ms dwell uses 256 positions and ten physical blocks
per word. The 40 ms dwell uses 64 positions and forty blocks. Both use
the row reference. This compares two complete format configurations with
the same RF, airtime, and nominal bandwidth budget. Differing sample
rates and tone maps affect the realized IQ and code geometry. Trial
seeds and payloads are paired. The shared Gaussian fade uses the same
absolute time reference across the two sample rates.

## Persistent narrow interference and robust reference

The paired row-reference and robust-reference arms use exactly the same
generated IQ, four opportunities of 122.88 s each, 10 mW, 150 dB net
loss, −140 dBm/Hz AWGN and 0 dB-Hz wanted `C/N₀` on the 0.5 Hz/1 ms
path. The continuous nuisance tone is centered at signed FFT bin +31
(193.75 Hz in the complex baseband). Its matched-bin power is 20 dB
above the thermal mean. It persists through silence and has an independent
initial phase per record. The robust-reference configuration estimates
persistent spectral shape before row normalization using received samples.
The result covers a fixed line and this matched noise ensemble.

Each of the four format or normalization configurations uses 15 independent
training records, 8 DATA records and 8 silent holdouts. The cutoff is the
strict maximum over the complete four-opportunity training records for its
own route. This gives the same marginal 1/16 calibration rank under the
respective matched ensembles. The spread calibration, DATA, and silent
seeds start at `e2593a818b6f6500`, `3d14a2d083ec1600`, and
`97e295c0b501b400`. The persistent-line roots are `d4dc355ab73f3200`,
`2246a49341d67600`, and `ad7ba8658e234a00` in the same order.

The four profile arms completed on Release executable SHA-256
`f371d6cf774084e471dc9e42cfe0f3afb46477ff5b79d1e9a0934922aef542f8`.

| Configuration | Frozen cutoff | Raw correct | Correct and clean closures | Silent admissions | DATA score range |
| --- | ---: | ---: | ---: | ---: | ---: |
| 20 Hz, 160 ms / 256 positions | 4.98450 | 7/8 | 6/8 | 1/8 | 3.925–5.870 |
| 20 Hz, 40 ms / 64 positions | 4.75919 | 8/8 | 7/8 | 0/8 | 4.730–9.152 |
| Persistent line, row reference | 15.95895 | 0/8 | 0/8 | 1/8 | 9.183–13.061 |
| Persistent line, robust reference | 5.00924 | 8/8 | 8/8 | 0/8 | 5.694–10.139 |

Every admitted DATA word was correct and cleanly completed. No DATA
record had extra post-DATA admissions or unavailable receipts. The
20 Hz comparison shows the result of changing the dwell and grid
together. The short-dwell receiver observes four times as many local
tone apertures and spends more computation. Receiver-only wall times
per complete record reached 0.364 and 1.433 s in the two spread cells.
With the line present they reached 0.556 and 0.759 s respectively. These
measurements shared the host with the day-length experiment and used
up to three independent records at a time. Peak native process RSS
was 18,376 KiB. The eight-record silent samples have limited resolution.

## Independent long-word cutoff qualification

The 60-minute Moderate profile uses the same 351 blocks per word,
0.5 Hz/1 ms channel, three apertures, 2 mW, 150 dB net loss, and
−140 dBm/Hz noise as the confirmation. The qualification freezes the
maximum over all complete opportunities in 31 new silent training
records before it reads the 12 fresh silent holdouts and 8 DATA records.
The marginal whole-record rank bound under exchangeability is 1/32.
Seed roots for calibration, DATA, and silence are `8d51b5ce30fd7100`,
`a4a03b8f0b752900`, and `5330c42dceb0a400`. None appear in the earlier
screen or confirmation.

Apply the fixed 6.5 cutoff to the same raw word and score receipts to
compare both admission policies. A clean closure in these records means
correct first DATA, no further admitted words, and two later completely
observed scored opportunities. The harness independently checks the
replayed closure predicate against the native calendar's result at the
frozen cutoff. The activation geometry remains a configured-calendar
laboratory case.

The qualification ran on the same Release executable as the wider-spread
and line-interference profiles. The independent 31-record calibration
froze the reported cutoff at 4.48031057824 before either holdout partition.

| Policy on the same receipts | Correct DATA | Clean closures | Records with extra words | Silent admissions |
| --- | ---: | ---: | ---: | ---: |
| Frozen calibration maximum | 8/8 | 7/8 | 1/8 | 2/12 |
| Fixed 6.5 | 8/8 | 8/8 | 0/8 | 0/12 |

The eight raw DATA winners were all correct with scores from 6.935 to
10.674. Neither policy admitted a wrong active word, and the records
had no unavailable receipts. Native decisions and clean closures agreed
with the same-receipt calculation. The lower cutoff gained no DATA in
this cohort and admitted extra words after DATA and on silent input.
This result supports retaining 6.5 for this diagnostic geometry. The
separate confirmation's correct raw 5.387 shows the sensitivity cost
that can occur at the higher cutoff. A matched-rank bound averages over
training and future records, with finite variation in the resulting
conditional false-admission probability.

Calibration, silence, and DATA took 164.81, 54.16, and 44.38 s with
three independent workers. The maximum complete record took 15.660 s
with 12.376 s receiver-only time and a 23 ms maximum ingest call. Peak
native process RSS was 18,088 KiB. The day-length screen shared the host
during parts of calibration.

## Low-spread dwell and bandwidth

The slow diffuse comparison uses 0.01 Hz full spread and 0.5 ms delay
at 2 mW, 156 dB net loss and −140 dBm/Hz receiver noise. The common
input `C/N₀` is −12.990 dB-Hz. Both variants use 352 positions, 1,024 s
active words, the row reference, and one nominal aligned aperture. One
uses 160 ms dwell and 100 physical blocks per word, with nominal grid
width 2,200 Hz. The other uses 1.6 s dwell and ten blocks, with nominal
grid width 220 Hz. The narrower configuration gives more elapsed support
at a fixed covariance lag count and a tighter frequency tolerance.
The measured contrast includes the changed dwell, spacing, and grid
bandwidth at the same input power and elapsed airtime.

Each arm uses seven independent calibration records, four blank holdouts
and four DATA records with seed roots `6f737a1ed44c3400`,
`18bace02d8eb0160`, and `bab0ab5b4fa66800` in this order. The frozen
maximum over the complete training intervals implies a nominal 1/8
matched-record rank. Payloads and channel seeds are paired across the
different sample-rate grids. Timing and carrier are supplied.

The short experiment used Release executable SHA-256
`17178cd4579e889ab8546a3bae2970287a344b9e0a958f45c888cf7e87cb12c5`.

| Configuration | Frozen cutoff | Raw correct | Correct DATA | Clean closures | Silent admissions | DATA range |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 160 ms / 2,200 Hz nominal | 4.71308 | 2/4 | 1/4 | 1/4 | 0/4 | 3.444–5.141 |
| 1.6 s / 220 Hz nominal | 4.97925 | 4/4 | 4/4 | 3/4 | 1/4 | 7.801–16.155 |

There were no wrong active words or unavailable receipts. The narrower
profile admitted one extra word after DATA. It improves raw recovery
and clean closures for these paired seeds at one tenth of the nominal
bandwidth. Receiver-only time per four-opportunity record reached 3.519 s
and 0.354 s, with 17 ms and 11 ms longest individual ingest calls. The
1.6 s geometry uses one tenth as many physical blocks. Each partition
used up to three independent workers. Peak native process RSS across
the campaign was 18,548 KiB. Four blanks leave rare-admission uncertainty
at either operating point. The longer dwell also reduces the frequency
error that fits a native bin.
