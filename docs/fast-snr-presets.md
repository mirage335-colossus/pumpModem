# Fast Expected and symbol-rate controls

The **Expected** dropdown selects how Fast uses the channel's reference SNR
for waveform selection and admission. Fast has capacity formats with coherent
single-carrier QAM and OFDM receive paths. Classic
APSK/convolutional operation is retired. Fast bounds every nonzero declared or
injected spread before waveform generation or source access. Tracked SSB and
acoustic QAM and the FSK receivers have separate geometry screens. The FSK
catalog has two single-group 31.25-symbol/s modes and a 125 Hz,
15.625-symbol/s binary mode. SSB can use the single pair. Acoustic profiles
can use a single pair or a 32-pair bank. With a spread declaration, Auto
evaluates coherent OFDM and tracked QAM against the channel bounds and uses FSK where the
supported QAM alternatives lack the room delay reserve or give lower
source throughput. Clean
QAM candidates also face the exact asymptotic source-rate and marker
screens below. **Auto: Tested** uses the declared SNR directly. FSK checks
its fixed timing floor, channel geometry, and receiver work budget. These screens
are engineering admission rules, not sensitivity or success-probability
claims.

The current waveform uses addressed ciphertext labels and a fixed nonce area
before DATA. Old physical and modeled results in this guide document the
earlier format. Their rates and success counts do not qualify the new
acquisition and equalization paths.

Native pre-data training lasts at least 3 seconds for Speakers / mic · short,
20 seconds for other clean profiles, and 40 seconds for FSK or a selected
adverse spread/selective-AM condition. FSK sends 24 seconds of addressed
settling tones, followed by the opening, training groups and fixed nonce
groups. The full pre-DATA schedule excludes the first DATA group's timing
word and lasts 63.552 seconds for 4-FSK or 84.672 seconds for 2-FSK.
With that timing word included, the first source symbol starts at 64.448 or
85.568 seconds, respectively.
Single-carrier acquisition fits a bounded recent training suffix. OFDM uses
independent training tiles. The 768-sample geometry spreads the nonce over
three tiles per acquisition bank. Long-delay OFDM uses six nonce tiles,
and the remaining OFDM geometries use one.
Single-carrier QAM normally uses at least 64 symbols/s, which keeps the
2,048-symbol coherent fit within 32 seconds. The stationary compact Short
option uses 1,024 symbols at 31.25 symbols/s. Loss of lock leaves missed
positions as erasures when synchronization returns. A
verified terminal ends reception immediately. Fast uses observed lock-loss
time in [missing-terminal cases](fast-mode.md#integrity-physical-completion-and-bounded-storage).

No measurement, negotiation or setting change occurs during transmission.
Configure both peers with matching resolved waveform settings and declarations.
**Speakers / mic · short** is the initial GUI channel. Its **Expected** choices
appear in this order.

```text
Manual
Auto: Tested 22dB SNR 17.5kHz bw
Auto: Baseline Generous 22dB SNR 17.5kHz bw
Auto: Generous -00%bw 20dB SNR 17.5kHz bw
Auto: Generous -20%bw 10dB SNR 17.5kHz bw
Auto: Generous -40%bw 0dB SNR 17.5kHz bw
Auto: Generous -40%bw -10dB SNR 17.5kHz bw
Auto: Generous -40%bw -20dB SNR 17.5kHz bw
Auto: Generous -40%bw -30dB SNR 17.5kHz bw
```

Selecting **Manual** retains the current waveform and usually clears the numeric
SNR assumption. The fixed cable APSK option keeps its required 70 dB declaration.
Receiver geometry and timing checks apply in every mode. Developer
edits to rate, constellation, LDPC or depth while **Tested** is selected use
the Tested SNR as an admission bound and produce a manual waveform.
Reselecting **Tested** restores automatic waveform selection. Switching
channels selects the new channel's Tested reference. The app remembers output
routing for each channel. Generous selects its waveform automatically and
disables manual waveform overrides.

Expected SNR remains a transmitter/receiver configuration assumption, not a
measurement of a live room or a feedback control. The GUI's separate measured
signal-SNR value is published during or after an eligible loopback test when its pre-test noise
baseline is comparable to the decoded payload observation. It reports the
reference bandwidth and observation age; it is omitted when the baseline,
occupied-band resolution, quietness or clipping checks do not support a
comparison. Ordinary Live and software Simulation do not produce a calibrated
physical SNR value.

## Reference bandwidth

| Channel profile | Tested and Baseline Generous SNR | Reference bandwidth |
| --- | ---: | ---: |
| Audio cable | 70 dB | 17.45 kHz |
| IC-7100 SSB · 2.4 kHz | 62 dB | 2.4 kHz |
| IC-7100 FM · voice band | 62 dB | 2.4 kHz |
| Speakers / microphone | 25 dB | 17.5 kHz |
| Speakers / mic · short | 22 dB | 17.5 kHz |

The standalone Fast CLI and native probes accept explicit SNR values for
reproducing the other operating points and measurements below.

## Generous calculation

**Tested** records a favorable reference for the channel and its waveform. For
the two speaker/microphone profiles the references are 22 dB for Short and
25 dB for Bulk, both across 17.5 kHz. The Generous labels declare a
channel SNR in the same band before applying the margins. Each waveform has
its own receiver requirements. Every Generous choice uses the same calculation
starting with the corresponding Tested waveform for the current channel,
spread and OFDM policy.
If **Force Disable** lacks a Tested waveform, Generous can use the Auto Tested
reference for its rate bound and still select only a single-carrier waveform.
If Tested fails a reception check, improve that waveform and then recalculate
its Generous derivatives. When Tested works, change the shared automatic
calculation to improve its extrapolations. Added-noise and frequency-loss
simulations check those extrapolations and constrain receiver admission.
[Short worst-spread validation](validation.md#short-generous-admission-under-noise-and-frequency-loss).

The common acoustic spread declarations use Short's Generous admission
as the coverage check for Bulk. This compares Baseline at each profile's
Tested reference and the numbered choices at their displayed SNR. For
an admitted choice, Bulk selects a native waveform when it passes the same
physical and receiver-budget checks and offers at least the shared waveform's
steady source rate. Otherwise it uses Short's qualified receiver and coding
with Bulk's preamble minimum and longer interleaving where needed for fades.
For inherited dense OFDM, the interleaver calculation spaces independently
masked DATA observations around the three-second Bulk interruption budget.
When the shared Bulk fallback admits compact tracked 4-QAM and the parallel
FSK bank, it keeps the compact carrier within its spread and SNR bounds.
This limits reliance on many usable tone pairs across the acoustic band.
Both acoustic profiles offer the same spread menu and reference bandwidth.
Explicit numerical stationary-delay declarations remain available on the CLI.
For no declared spread, Bulk Tested uses the two-observation stationary
4-QAM waveform. Its Baseline Generous and Generous 20 dB choices inherit
that waveform through the same calculation; Generous 10 dB already selected
two observations. The first three choices estimate about 7.05 kbit/s for a
50 MB source, versus 13.97 kbit/s with the earlier one-observation geometry.
This reserves more evidence across frequency and time, not a proven success
probability for every room. The Short/Bulk availability crosswalk did not
change. Updated acoustic nonce formats require matching endpoint builds.
[Bulk acoustic receiver coverage](validation.md#bulk-acoustic-receiver-coverage) ·
[Bulk acoustic interruption recovery](validation.md#bulk-acoustic-interruption-recovery).

Both speaker/microphone profiles budget 7 dB of extra ambient noise (`6 + 1` dB)
and a 19.6 dB signal-to-residual-error ratio (`20.6 − 1` dB). The 20.6 dB
reference comes from held-out linear prediction on 25 known OFDM training
blocks in a room capture. It includes distortion, timing error and channel
variation. The budget adds the residual error power to the padded ambient
noise power, which may count some ambient noise twice.
[Room measurement](validation.md#fast-acoustic-room-presets).

Acoustic starts with 20% bandwidth loss. Acoustic `-00%bw`,
`-20%bw` and `-40%bw` add zero, 20 and 40 percentage points, respectively,
for total allowances of 20%, 40% and 60%. FM starts at 0.1%. Its
`-00%bw` and `-01%bw` labels correspond to 0.1% and 1.1%. SSB starts at 5%.
Its `-00%bw` and `-05%bw`
labels correspond to total allowances of 5% and 10%. Audio cable starts at
0%, and its `-00%bw` and `-01%bw` labels correspond to total allowances of
0% and 1%.
**Baseline Generous** uses the Tested SNR and the selected channel's base
allowance. OFDM rounds a positive loss allowance up to whole active carriers.
A parallel FSK bank rounds up in whole groups. Single-carrier
waveforms use a fractional effective-bandwidth allowance.

Every Generous selection, including Baseline Generous, also extends its
resolved pre-DATA waveform by at least 20% for Speakers / mic · short
and at least 40% for every other channel profile. The full-length
acoustic profile uses 40% even when it selects a Short waveform. The
schedule rounds up to a legal symbol, OFDM block or FSK training group.
The application shows the resulting training duration in Modem details.
The optional tape timestamp precedes the waveform counted here.

The extra QAM symbols give the audio and radio paths more time to settle.
The receiver fits the current channel over a bounded window. In the compact
long-delay acoustic opening, the reserve adds frequency- and time-diverse
nonce observations while preserving the original observation times. The
full-length long-delay opening keeps an early timing candidate available
while checking the regular opening on its own evidence. Active FSK
uses the extra groups for live timing updates. All added symbols use the
existing outer keystream and independent coordinates. The SNR, bandwidth
and coding reserves are calculated as before. Payload rate after the
preamble stays the same.
Match the build and settings at both ends when using the extended
preamble. For an earlier Generous recording, use the matching prior build.
[Block-by-block Doppler handling in acoustic OFDM](https://www.mit.edu/~millitsa/resources/pdfs/shengli-joe.pdf#page=1) ·
[Recent delay-scale channel estimation comparison](https://arxiv.org/abs/2508.21373).

For a candidate occupying bandwidth `B` and reference bandwidth `W`, the
noise-to-signal ratio is `n = (B/W) × 10^((m − s)/10) + e`. Here `s` is the
displayed SNR. Acoustic channels use `m = 7` dB and `e = 10^(−19.6/10)`.
Audio cable, SSB and FM use `m = 4` dB and `e = 10^(−51/10)`. With `q` as the surviving
bandwidth fraction, the occupied-band design SNR is `10 log10(qB/(Wn))` dB.
Short FSK uses the timing or tone-contrast calculation below for receiver
admission.
The surviving-band Gaussian capacity screen uses `qB log2(1 + 1/n)` bits/s
for every candidate. These expressions model flat ambient noise and equal
power across the occupied band. [Parallel-channel
capacity, Tse and Viswanath §5.3.3](https://web.stanford.edu/~dntse/Chapters_PDF/Fundamentals_Wireless_Communication_chapter5.pdf#page=16).

For example, the clean Short 8,192-sample FFT at 48 kHz has 2,987 active
carriers. Baseline Generous reserves 598 of those carriers, leaving about
14.00 kHz of modeled usable bandwidth. At the 22 dB declared reference,
the calculated admission SNR is 12.74 dB.

The resolver selects an admitted source rate at or below the Tested rate.
**OFDM Auto** tries the Tested QAM carrier arrangement when available.
It can lower the constellation order or code rate and narrow the occupied
band within the receiver's supported geometry. It also considers compatible
single-carrier QAM and FSK fallbacks. Where Short Tested uses an FSK bank,
Generous compares the admitted bank with compact QAM and single-group FSK
using estimated steady source rates after framing and coding. **Force
Disable** restricts the comparison to single-carrier waveforms. Changing
the spread or OFDM policy recalculates the choice. Modem details shows
the resolved carrier type and symbol rate.
For single-carrier QAM and FSK, the smallest standalone message must fit
the 1,200-second live loopback limit.

For Short with **Doppler / delay** set to **None**, the 10 dB Generous choice
uses OFDM. The 0 dB choice selects single-carrier 4-QAM at about 318 symbols/s
in 382 Hz, with half-rate 1,944-bit LDPC. It budgets 60% bandwidth loss. A
public message with 60 encoded source bytes takes an estimated 26.32 seconds
including the trailing reserve. The same calculation at −10 dB budgets
about 32 symbols/s, which admits the stationary compact 4-QAM waveform at
31.25 symbols/s and 37.5 Hz occupied bandwidth. Its 1,024-symbol coherent
fit takes 32.768 seconds. This keeps the fitting window close to the
32-second bound of the 2,048-symbol fit used at 64 symbols/s and above.
The existing spread and selective-fading admission checks still apply.
The −20 and −30 dB choices do not budget enough energy for this geometry.
[Native low-SNR checks](validation.md#complete-short-suite-and-generous-holdouts).

For multicarrier candidates the nominal code rate must fall below the surviving
carrier fraction. The placement of lost carriers can still affect acquisition,
tracking and iterative decoding. Single-carrier QAM charges the surviving
fraction against its received signal power and modeled usable bandwidth. A
narrower occupied band collects less ambient noise power at equal received
signal power. The residual-error term models the error remaining after
equalization and limits the gain from narrowing. A deep notch inside the
narrower band can exceed that allowance and disrupt timing or decoding. A
choice stays disabled when the budget or receiver limits reject every candidate.
[LDPC decoding under block fading, Boutros et al.](https://arxiv.org/abs/0710.1182) ·
[Single-carrier equalization near spectral nulls, Cuypers and Moonen](https://doi.org/10.1186/s13638-016-0591-7).

For Short **Acoustic worst 0.5Hz 35ms**, the full long-delay OFDM band fits
Baseline and 20 dB Generous with half-rate LDPC at an estimated 533.9 bit/s
in AMATEUR zeros. Their design SNRs are 12.74 and 11.17 dB across 17.5 kHz.
At 10 dB and a 40% loss allowance, the same calculation selects the narrower
0.5–11 kHz geometry at half rate. It gives about 2.84 dB per active symbol
and reserves at least 128 held marker tones after a contiguous notch.
At 0 dB and 60% loss the same power calculation would require a band below
700 Hz to reach the 2.8 dB marker screen. Holding 128 tones from the marker
comb after that loss requires about 15 kHz.
[Short low-SNR validation](validation.md#acoustic-worst-at-10-db-generous).

The rounded budget for the 5.859 Hz long-delay grid allows at most 118
active tones at 0 dB, ten at −10 dB, and zero at −20 or −30 dB. The current
geometry needs at least 512 active tones. A narrower geometry would also
need enough observations across time and frequency for timing, the nonce
and physical completion. [Reproducible marker budget](../_appraisal/algorithms-fastModem/fast_short_long_delay_marker_budget.cpp).

The nominal code-rate screen gives no guarantee for a specific placement
of missing carriers. In a native mapping and codec check, a contiguous
60% hole left every long-delay coded label with a surviving observation
and the decoder recovered exact bytes. A constructed dispersed 20% mask
erased 2,460 of 3,072 label positions and failed Reed–Solomon. The fixed
DATA comb lets that mask concentrate on a subset of carriers. These
erasure-only results confirm that accounting for the number of coded
observations can improve a contiguous-hole estimate, while dispersed
loss needs a separate diversity check. [LDPC diversity under block fading](https://arxiv.org/abs/0710.1182).

In a separate erasure-only calculation, rotating the frequency roles
through four bin residues over the 17 existing DATA tiles recovered the
same encoded source on that dispersed mask. A mask retargeted to the
rotation erased 446 of 3,072 labels and still decoded. This comparison
gave the decoder ideal observations on all surviving tones. In the
existing waveform a 373-tone periodic mask can erase the entire
independent DATA marker comb, just 12.5% of the 2,987 active bins.
Changing DATA interleaving alone would leave that marker loss. An
on-air rotation would also need matching acquisition, channel
estimation, nonce, and marker checks.

With a Doppler width of two RMS deviations, `πBT` is the RMS angular
rate times the observation length. At the padded Acoustic Worst delay
of 42 ms and width of 0.6 Hz it is 0.079 at one delay spread. At the
padded Aurora Worst delay of 13.2 ms and width of 66 Hz it is 2.74.
The latter leaves little separation between an observation that spans
the echoes and one short enough to treat the channel as static. The
flat-noise Shannon estimate also assumes the receiver can estimate the
channel. A common Doppler resampler cannot cancel the independent
diffuse components in this model. [OFDM with unknown diffuse fading](https://arxiv.org/abs/1107.0639) ·
[Common-motion acoustic resampling model](https://doi.org/10.3390/jmse12081271).

For the slow-spread Short OFDM family, the rate ceiling can rise to 3/4
when the declared delay, multiplied by the user's search margin and the
1.2 selection factor, is at most 6 ms. This uses the 5 ms room control as
its reference. The same live setup at 35 ms recovered exact payload at
rate 1/2 and lost coding cycles at rates 2/3 and 3/4. At 20% modeled loss,
the shorter-delay profiles can retain rate 3/4 at an estimated 851.6 bit/s.
At 40% loss they use rate 1/2 and the narrower band, for about 331.4 bit/s.
The full-band code rate and kept bandwidth depend on the receiver's delay
and marker checks as well as surviving-band source capacity.
[Short rate and sensitivity calibration](validation.md#short-expected-throughput-and-sensitivity-calibration).

Compact Short 4-QAM uses the same 125-symbol/s, 1.5 kHz waveform with
half-rate, 1,944-bit LDPC. Admission uses energy per symbol and reserves
power for gain interpolation across each pilot interval. If the padded
Doppler width is `B` in hertz over two RMS deviations, the angular RMS
spread is `πB`. A unit-power diffuse channel has RMS gain change bounded
by `πB × dt` over time `dt`. For an ideal linear interpolation at
fraction `u` between pilots separated by `T` seconds, the model charges
the squared error bound `[2u(1 − u)πBT]²`, averaged at the DATA symbols,
against the marker SNR budget. The check estimates headroom for the
existing receiver. Fading, pilot-estimation errors and a narrow notch can
still cause acquisition or decoding failure.

Short **HF Common** uses the faster 32-pair bank in Tested, Baseline
Generous and the 20 dB choice with OFDM Auto, at about 36.2 bit/s. The
40% bandwidth loss at 10 dB excludes the one-observation bank and compact 4-QAM fits
at about 24.1 bit/s. The padded gain-interpolation budget puts that
same carrier below the 6 dB marker threshold at 0 dB. Longer modeled
transfers showed failures at that level even though some short examples
completed. The 0 dB compact option is admitted for shallower declarations
where the calculated tracking budget fits. Its admission expresses
the modeled margin.
[Short rate and sensitivity calibration](validation.md#short-expected-throughput-and-sensitivity-calibration).

### FSK fallback and timing limits

FSK candidates keep the catalog tone spacings and symbol rates. Generous
applies the same power and bandwidth-loss budget to each candidate and checks
its acquisition timing, spread and receiver workload. With fixed total received
power, parallel FSK divides that power between groups. The loss allowance
rounds up to whole groups, so the baseline reserves 7 of 32. The Gaussian
capacity calculation across the FSK band is optimistic because the span
includes gaps between tones. A deep notch can remove a tone alternative even
if the aggregate budget passes.
[Parallel FSK appraisal](validation.md#parallel-binary-fsk-appraisal) ·
[Effects of timing and frequency errors in noncoherent FSK](https://ntrs.nasa.gov/citations/20060039373).

The modeled design level must meet the 40.5 dB-Hz timing floor for ordinary
31.25-symbol/s FSK. Short checks that floor using the receiver's raw preamble
calibration. At the minimum supported native rate of 44.1 kHz, the centered
half-symbol calibration window contains 705 samples. Charging the full
32 ms symbol's residual to that window gives a normalized error power
`e_cal = e × (0.032 × 44100) / 705`. The timing estimate uses remaining
tone amplitude `sqrt(q) − sqrt(e_cal)` and adds `e_cal / (44100/2)` to the
ambient noise density `10^((m − s)/10) / W`. This reflects how the receiver
estimates residual variance on raw samples and scales it to the analysis
rate.

Short also checks tone contrast separately in the 24 ms observation used
for the addressed pilots. The full modeled symbol error can concentrate
in this window, giving an amplitude error bound of `sqrt(e × 32/24)`
on each unit-norm projection. The check subtracts that bound from the
wanted tone amplitude and adds it to the strongest nominal rival response.
The rival response uses the largest absolute overlap of the sampled tone
templates at the catalog separations. For amplitude gap `g`, noise below
`g/2` in all tone projections preserves the winner. A union bound
across the opening and independent confirmation requires at least 95%
modeled probability of all their hard tone decisions being correct.
This bound concerns tone decisions alone. It assumes bounded error per
symbol and flat Gaussian ambient noise independent of the modeled
residual. A deep notch or concentrated
interference can exceed that model. [Native FSK results with
bounded acoustic path motion](validation.md#fast-fsk-with-bounded-acoustic-path-motion).

The ordinary Short 4-FSK fallback at 31.25 symbols/s and 31.25 Hz tone
spacing gives a timing design level of 41.22 dB-Hz at 10 dB with 40%
modeled bandwidth loss. At 0 dB and 60% loss the timing design level
drops to 29.12 dB-Hz. For HF Common, the current selector compares this
fallback with the faster compact 4-QAM.

The Short 125 Hz receiver compares five 31.25 Hz FFT bins on each side of
each pair. With `G` equally powered groups, the nominal ratio of signal to
noise in one pair's 312.5 Hz decision band is
`C/N₀ − 10 log10(G × 312.5 Hz)` in dB. The Short floors are 12 dB for the
single pair and 14 dB per pair for the 32-group bank, or approximately
−5.48 and 11.57 dB respectively across the 17.5 kHz reference with all groups
present. For a single pair receiving diffuse spread, the floor is 7.4 dB
across the same band when the padded delay is at most 3.6 ms and the padded
Doppler width is at most 12 Hz. Both use the user's search margin and the
1.2 selection factor. Within this envelope, the 32 ms Hann aperture and
correlated-bin energy calculation leave room for the held-word error
allowance under the modeled diffuse conditions.

With Short **Aurora worst 55Hz 11ms**, OFDM Auto uses the bank for
Baseline and 20 dB Generous. It reserves seven missing groups, limits marker
verification to 24 strong group decisions per cell, and keeps nonce bytes
and differential DATA pairs local to each group. The SNR screen divides
surviving power across surviving groups. Baseline and 20 dB Generous use
the same receiver checks and correspond to 11.99 and 10.61 dB after the
group loss. [Short Aurora holdouts](validation.md#aurora-worst-parallel-fsk-with-missing-tone-groups).

When none of the ordinary candidates meet the Short Generous margin
budget, OFDM Auto can use the bank with eight independently masked
observations per coded label. Longer marker folds retain 18 strong group
decisions per cell. Reserving 13 missing groups still leaves one other
group for a transient fade. The selector applies the qualified 5.24 dB
floor to each surviving pair's uncombined SNR in 312.5 Hz.
A contiguous 13-pair notch leaves four to six observations per
logical lane. A fixed dispersed mask can completely erase at most six
logical lanes, or at most 12 of the 60 nonce bytes. The native models
include that dispersed placement and the 40 nonce parity bytes still
have room for other errors. HF Moderate, HF Worst and Aurora Worst use
this schedule at 10 dB Generous, at about 9.06 bit/s.
[Short diversity validation](validation.md#complete-short-suite-and-generous-holdouts).

With OFDM Force Disable, those choices select one 125 Hz pair at 15.625
symbols/s. The two tones carry equal
mean power. If `q` is the surviving fraction, the weaker tone may retain
only `2q − 1` of its power when the entire loss falls on that tone. The
receiver budget uses this lower fraction. A 20% average loss leaves at
least 60% of each tone's power in this model. The 10 dB choice budgets 40%
average loss, so the weaker tone can retain just 20%. This gives −10.08 dB
of design SNR in 17.5 kHz, about 7.40 dB in the 312.5 Hz decision band.
The single-pair fallback thus fits at 10 dB for **Aurora Best** and
**EME Focused** under the shallow-delay check and gives about 2.08 bit/s.
OFDM Auto also retains this single pair when it passes the margin check.
The diverse bank's EME Focused model trial missed acquisition. At Aurora
Worst the single pair still needs the 12 dB floor, and an automatic
receiver can use the diverse bank instead.
At 50% loss or more, the budget permits complete loss of a tone. A notch
covering the entire pair can prevent reception regardless of nominal SNR.
[Short rate and sensitivity calibration](validation.md#short-expected-throughput-and-sensitivity-calibration).
On the long **Speakers / microphone** profile, the 125 Hz constellation
has a 22 dB admission floor in 17.5 kHz. The occupied-band calculation for
ordinary 4-FSK on that profile caps its timing design level at about 38.35 dB-Hz.

Earlier SSB calculations at 10 dB and **HF common 1Hz 2ms** estimated
4.53 bit/s with four-tone FSK. Those calculations used the former SSB
reservations. Current automatic choices start from the 62 dB reference,
with the margins described under [IC-7100 SSB](#ic-7100-ssb).

## Tested reference waveforms

At the measured acoustic room settings, Short Auto with no declared spread
uses an 8,192-sample FFT with uniform 4-QAM loading from 500 Hz to 18 kHz
and small half-rate LDPC blocks.
Its common LDPC/RS codeword uses two independently masked observations per
label on separated carriers and tiles. Bulk uses the same nominal band
with 4-QAM OFDM, rate 1/2 and depth sixteen. Every active block occupies one
FFT interval. The 4,096-sample equalizer memory is a local receiver setting.
**Acoustic worst 0.5Hz 35ms** uses dense tracked OFDM with 8,192-sample
tiles, an admitted 42 ms delay span and multiple distinct nonce
observations. Short's clean default uses a
three-second acquisition floor plus its nonce block. Dense OFDM also serves
the slow-changing Bulk declarations within the tracked delay and Doppler
bounds. Where native OFDM lacks the room-delay reserve, Bulk Tested
prefers compact tracked 4-QAM if the shared selector would choose the
parallel FSK bank and the compact receiver meets the declared spread and
SNR checks. HF Common meets these checks and uses a 125-baud carrier
centered at 1.5 kHz. Its estimated sustained public rate is 49.1 bit/s.
With OFDM forced disabled, Bulk also uses this compact receiver when its
spread and SNR checks admit it and its native fallback would use FSK.
EME Focused, HF Moderate and Aurora Best still use Short's parallel FSK
bank geometry. HF Worst and Aurora Worst use the
same 32-pair constellation at their default Expected SNR of 22 dB for Short
and 25 dB for Bulk. Short estimates 36.2 bit/s in AMATEUR zeros and
22.0 bit/s with encryption. Bulk's four-frame interleave estimates
73.7 bit/s in AMATEUR zeros by spreading burst loss and amortizing framing.
Both use 125 Hz spacing within each pair, 15.625 symbols/s per group, and
native 48 kHz capture.
An explicit choice of the 125 Hz binary constellation retains that tone
spacing and symbol rate under **Force Disable**. The policy resolves one
group with a 4 kHz center and its own fixed timing schedule. Returning to
**Auto** restores the parallel waveform where its receiver and profile
admission checks pass.
[Acoustic spread trend checks](validation.md#fast-acoustic-spread-trend-checks).

With Short Tested and OFDM Auto, **HF Typical** uses slow-spread OFDM.
**HF Common** uses the 32-pair bank after the 2,048-sample OFDM candidate
missed acquisition in the room despite recovering the payload in diffuse
simulation. The bank delivered the same live message exactly. With
**Force Disable**, these two declarations can use compact tracked 4-QAM
at 125 symbols/s centered at 1.5 kHz. The compact receiver admits up to
2.4 ms of delay and 1.2 Hz of Doppler width after the user's margin.
The 22 dB Tested SNR is specified over 17.5 kHz.
[Short rate and sensitivity calibration](validation.md#short-expected-throughput-and-sensitivity-calibration).

Short **EME Focused**, **HF Moderate** and **Aurora Best** use the parallel
bank at the same Expected SNR.
The moving broadband Short QAM receiver fits 7.5 ms of signal delay.
The independently measured 20 ms room echo-energy contour, plus the
declared spread, gives a larger receiver-design reference for this
waveform. Short Auto applies the fallback when effective Doppler is at
least 5 Hz, the 768-sample QAM candidate lacks this delay reserve, and
the bank admits the declaration. The 5 Hz selection boundary includes
the 6 Hz EME case with the 20% spread selection factor. The room contour
describes measured energy and the fitting limitation of this receiver.
The explicit 768-sample QAM geometry remains available by selecting
4-QAM after Auto selects the bank, or with `--ofdm-fft 768` on the CLI.
[Acoustic qualification](validation.md#fast-short-acoustic-hf-typical-and-hf-moderate-retest).

For the CLI, request these Auto geometries with `--profile acoustic
--expected-snr 25` or `--profile acoustic-short --expected-snr 22`. A bare
profile option selects the CLI's manual reference geometry.

For QAM under a diffuse declaration, the per-carrier symbol rate must be
at least `5B` and at most `1/(2D)`, where `B` is Doppler width in hertz
and `D` is differential delay in seconds after margin. Nominal Aurora Best
allows 50–166.7 symbols/s per carrier. The moving 4-QAM OFDM candidate
with 62.5 Hz spacing fits those rate bounds, but the room's Aurora Best
QAM live tests failed. The 32-pair bank completed the Short live trial
at a 22 dB declaration, with the fading model applied before playback.
Nominal Aurora Worst requires at least 275 symbols/s for Doppler and at
most 45.45 symbols/s for delay. The same bounds apply to each carrier in
QAM OFDM. Increasing Expected SNR leaves the timing interval empty.
Modem details displays this conflict when Auto selects the FSK fallback.
[Aurora live checks and parallel FSK appraisal](validation.md#fast-aurora-live-loopback-and-parallel-fsk).

### Audio cable

The high-rate choices use the 350–17,800 Hz band at 17,107.84 symbols/s
with 2% root-raised-cosine rolloff and sixteen LDPC frames per cycle.
**Auto: Tested** declares 70 dB over this band. **Baseline Generous** starts
from the same declaration. The numbered Generous choices apply the same
ambient and residual reserves before selecting the fastest qualified waveform.

| Expected | Waveform | LDPC | Estimated 50 MB encoded goodput |
| --- | --- | --- | ---: |
| Tested 70 dB | 24-bit APSK | 6/7 | 308.23 kbit/s |
| Baseline Generous | 19-bit APSK | 6/7 | 252.52 kbit/s |
| Generous 60 dB | 18-bit APSK | 8/9 | 248.94 kbit/s |
| Generous 50 dB | 16-bit APSK | 6/7 | 217.21 kbit/s |
| Generous 40 dB | 13-bit APSK | 5/6 | 172.26 kbit/s |

Both peers select the matching Expected waveform. Device sample rate and
playback gain are local. Developer mode also offers the established 24-bit
APSK at rate 5/6 and the 22-bit QAM at rate 8/9. On the CLI, use
`--profile wire --expected-snr 70` for Tested, `--profile wire --cable-apsk`
for the fixed rate-5/6 APSK, or `--profile wire --expected-snr 70 --qam 4194304`
for the 22-bit QAM. The CLI retains the 65 dB and 62 dB QAM profiles.
All use the existing addressed outer keystream and source authentication.
[Multi-density cable qualification](validation.md#multi-density-cable-expected-profiles) ·
[Generous 60 dB qualification](validation.md#audio-cable-generous-60-db).

Audio cable permits only the **None** delay/Doppler declaration. This
applies to Automatic and Manual modes, the controller suite and the native
receiver. The selected Tested waveform and stationary cable OFDM require
zero configured shift, at most 100 ppm of clock error and 0.5°/√s phase
diffusion after margin. **Force Disable** leaves the dense single-carrier
candidates available. Manual controls allow other admitted geometries.

Cable **Baseline Generous** uses the 70 dB reference, 4 dB of ambient
reserve (`3 + 1` dB), and zero frequency-response loss. Dense single-carrier
candidates in the qualified band use a 54 dB signal-to-residual-error
allowance. This conservatively budgets the wire receiver's measured
known-symbol error. Other cable waveforms retain the 51 dB allowance. The
shaped waveforms use density-specific amplitude calibrated against the
matching square-QAM waveform's PCM crest.
Each Expected SNR describes the received power of its selected waveform
relative to noise across the full reference band. The noise used for suite
tests follows that waveform's signal power. The original 51 dB allowance
comes from the roughly 52 dB equivalent of 0.25% decision-directed EVM in
the earlier 4096-QAM OFDM 2 MiB transfer, with a 1 dB reserve. This estimates aggregate error on the measured
route. The model adds equivalent error power to the ambient power, which
can count some ambient noise twice and approximates cable distortion.
Decision errors can bias this EVM estimate, especially at lower SNR or
with dense constellations. The idle PCM analysis supplies the independent
reference here. [Mahmoud and Arslan, EVM and SNR in nondata-aided receivers](https://doi.org/10.1109/TWC.2009.080862).

The 60, 50, 40, 20 and 10 dB choices show `-00%bw` and reserve no carrier loss.
The 0, −10, −20 and −30 dB choices show `-01%bw` and budget 1% total.
All retain the cable's 17.45 kHz SNR reference, even when the modem selects
a narrower occupied band.

The system audio device remains the default. Both peers use the same fixed
baud rate and center frequency for the selected waveform regardless of
their audio device or local sample rate. The band includes part of the
low-frequency rise and shared-server rolloff. The measured 44.1↔48 kHz
path loses about 3.1 dB at the upper edge. The equalizer and selected codes
were checked with this response and a more restrictive modeled shoulder.
Explicitly configured wider cabled QAM can use the application's wider
19.845 kHz converted passband at 44.1 kHz. Sound server and analog filtering
remain properties of the local route.
[Default-route measurements](validation.md#fast-audio-cable-common-default-route-bandwidth) ·
[Wider-band measurements](validation.md#fast-audio-cable-193-khz-bandwidth-experiment).

For full-band dense single-carrier candidates, the receiver fits a bounded
equalizer on the known opening and verifies it against independent symbols.
DATA markers verify timing and phase. The ordinary dense-cable DATA pilots
are scored through the equalizer held at the start of each word. Usable words
update the channel and soft-decision scale. The receiver retains that state
through a poor word and handles a separately verified common phase step
without treating it as a frequency change.
Verified markers and pilot words also track common gain. Two independently
checked halves must agree before the receiver changes the scale. For a
usable pilot the gain correction is interpolated over the preceding DATA
group. A poor word still erases that group, even when its gain evidence
is strong enough to reset the scale for the next group.
The dense-cable QAM selector requires 1.2 dB of headroom above its flat
finite-code estimate. APSK uses the SNR floors qualified on the paired cable
response and clock models, subject to the same design and throughput
budgets. The 60 dB declaration gives an effective design SNR of 51.88 dB
in 17.45 kHz and selects 18-bit APSK with rate-8/9 LDPC. At 50 dB, the
selector admits 16-bit APSK with the verified
equalized-marker refinement. The Tested rate-6/7 waveform has eight
repairs per 255 source rows for long transfers. A single first group of up
to 25 MB of encoded payload sends one
repair to cover a row lost during initial receiver settling.
At 65,536 constellation points and above, an independently accepted DATA
marker also refines the current sampling time and phase after equalization.
It checks at most two local curvature steps around the live marker. This keeps raw-filter
distortion out of the high-order timing correction and retains the address
and held marker proof used to admit it. The held equalized opening marker
also anchors phase before the protected nonce.
[High-density cable validation](validation.md#fast-audio-cable-high-order-tested-waveform).
The highest order uses a 41-tap equalizer, an energy-weighted phase-slope
fit checked against disjoint preamble symbols, and error calibration from
the first verified DATA marker. Consecutive verified pilots estimate the
remaining phase uncertainty within a group. The receiver uses that estimate
in its soft bit weights and continues to use the existing pilot evidence
for timing, lock and completion. Rate-6/7 24-bit APSK uses the already-masked
fill bits of its partial DATA labels to refine phase within the current
verified pilot group.
For 22-bit QAM and the dense cable APSK modes, a missed timing word can
start a bounded search for the current nonce-addressed pilot within 45 ms
of its expected position. Quiet pilot windows leave the two full searches
per frame-marker epoch available. A missed frame marker requires independent
support from the next scheduled pilot as well. Recovery keeps the original
interval positions and emits uncertain DATA as erasures.
[Dropout recovery validation](validation.md#audio-cable-generous-60-db).
Selecting the dense 22-bit cable configuration with rate-8/9 LDPC and
16-block interleaving reserves four repair rows in each long group of
255 source rows. At or below 25,000,000 encoded bytes the 22-bit schedule
sends one repair row for early DATA loss. Other cable orders send zero or
one under their established short schedule. The maximum repair count
is part of the addressed waveform identity at every transfer length.
Both endpoints need the matching program version and profile settings.
`--profile wire --expected-snr 70 --qam 4194304` selects 22-bit QAM in the CLI.
On the dense schedule, eight independently addressed pilot symbols check four
DATA intervals at a time, and a short frame marker arrives every 64 intervals.
This leaves less than 0.69 seconds between frame markers at either rate and
stages at most four physical intervals for phase correction. An incomplete
last group uses its own held timing word before the terminal. Each physical
interval retains its Arbitrary anchor and differential comparisons still reset
every pair. Training, nonce and terminal retain their full observation sizes.
The outer keystream masks every scheduled label after line coding, including
pilots and repair rows. The eight-symbol pilots retain their residual check.
The ideal independent Gaussian comparison is a design reference. Presence
tests also exercise the actual matched filter and adaptive receiver under
noise. Both peers need matching updated builds.
[Bit-metric rate analysis](https://arxiv.org/abs/1709.10393) ·
[DVB-S2 table B.9](https://www.etsi.org/deliver/etsi_en/302300_302399/30230701/01.04.01_60/en_30230701v010401p.pdf#page=48).

Generous also considers stationary OFDM, with 32,768 samples per block and
4,096 samples of receiver equalizer memory. For OFDM candidates, the resolver
charges the code rate `R` to the surviving fraction `q`. It requires `R/q` to stay
at or below the Tested rate and evaluates the payload density per surviving
tone. The SNR budget also adds `10 log10((1−R)/(q−R))` dB as the fraction
of parity left to cover errors on the surviving tones decreases. That term
is an engineering allowance for lost parity. Actual decoding under selective
loss also depends on receiver fit and the distribution of LDPC evidence.
For explicit calculations above 2% loss, cable Generous OFDM uses a
1024-QAM ceiling. At 20% loss, a 4096-QAM 2/3 candidate failed one modeled
clock-extreme notch holdout while 1024-QAM 2/3 recovered it.
[Bit-metric decoding analysis](https://arxiv.org/abs/0805.1327).

For stationary cabled OFDM the equalizer accepts its flat-path shortcut
only when the fit error is below the lesser of 1% and the squared
distance to the nearest QAM decision boundary. This can select the
bounded impulse fit when aggregate training energy hides a narrow
frequency-response null. The impulse fit measures the attenuated tones
before they contribute to the first decoder cycle. Opening clock fits
also weight the known QAM observations by their symbol energies, so a
pair with a point close to the origin supplies less noisy phase evidence.

When the cable OFDM calculation must narrow below half the original band
to concentrate energy, it uses half-rate 4-QAM and targets at least 8.25 dB
per surviving tone. The floor is calibrated against decoding at low signal
power with a notch. A wider result keeps the regular coding-rate calculation.
The selector halves the interleave depth only as needed to keep one
coding cycle within 90 seconds, down to a single frame. Wideband candidates
can use the Tested depth for higher sustained throughput.

Tested and the wideband Generous choices derived from it use the same
[cross-cycle erasure code](fast-capacity-codec.md#audio-cable-cross-cycle-erasure-protection).
The wide cable schedule stages up to 255 source cycles in one fixed group.
For an encoded source of up to 25,000,000 bytes within that group, the
transmitter sends one repair row if there are at least 32 source rows.
This covers a single erased row and costs at most 3.125% of source-row
airtime. Smaller transfers omit the suffix. Above 25,000,000 bytes it budgets a
three-second interruption and 1.5 seconds for tracking recovery. This
bounds the number of affected rows by `ceil(4.5 / T) + 1` for minimum row
duration `T`. This can select three repair rows even when older, slower
settings needed two. Three repair rows cost about 1.2% airtime in a full
group. The receiver follows
the locally selected schedule and accepts a shortened group only after
physical completion. More than the available repair rows can still be lost
in a single group. Automatic compares delivered large-file rates after
qualifying the inner waveform against the Tested and channel bounds.
[Coding delay and erasure bounds](https://arxiv.org/abs/1801.04241) ·
[Simultaneous burst and isolated losses](https://arxiv.org/abs/2405.06621).

For ordinary cable single carrier, the Generous calculation also budgets for
the equalizer and timing servo. It requires an ideal square-QAM symbol decision
rate of about 90% under Gaussian noise, using the two-axis bound with an `erfc`
argument of 1.38, and adds 6 dB to the finite-decoder estimate. The 20 dB
**Force Disable** case uses rate-3/4 16-QAM and a five-source, two-repair group.
It passed both clean and interrupted modeled holdouts at +99.003 ppm.
[Single-carrier holdouts](validation.md#three-second-audio-cable-interruptions).

Full-size cycles at least 60 seconds long use their existing inner interleaver,
where the outage occupies a much smaller share of the cycle. The compact
single-carrier choices also use their existing inner code. At the slowest
cable setting, the receiver refers the held pilot fits to a common phase using
its tracked carrier slope before interpolating between them. This preserves
usable phase when a missed marker leaves adjacent pilot centers more than half
a carrier turn apart. [Interruption validation](validation.md#three-second-audio-cable-interruptions).

When the wideband candidates lack symbol energy, the resolver considers
the compact, half-rate 4-QAM receiver at 125, 31.25 and 15.625 symbols/s. These
geometries reuse the acoustic compact receiver with the cable's waveform
identity. Single-carrier admission applies the bandwidth allowance as a power
budget. A short, deep spectral notch is a separate condition, and its
position relative to the pulse and carrier matters. At −20 dB, the margin
leaves about 18.46 dB-Hz of effective carrier-to-noise density. Meeting the
6 dB marker floor requires at most 17.6 symbols/s, so Auto selects
15.625 symbols/s. This choice trades several minutes of transfer time for
weak-signal text reception. The GUI reports 3.98 bit/s of steady public
payload. The preamble-based carrier fit improves symbol timing at that rate
and the loopback reserves enough capture for one
additional physical-presence observation. At −30 dB, the effective density
falls to about 8.46 dB-Hz and the same floor allows only about 1.76 symbols/s.
At that symbol rate, retaining the compact schedule would put even a short
text transfer beyond the live-loopback time budget.
[Weak-signal cable checks](validation.md#cable-specific-noise-residual-and-bandwidth-allowances).

#### Earlier cable operating points

The earlier cyclic-prefix OFDM geometry estimated 59.41 kbit/s steady encoded
payload. The former single-carrier 36 dB preset estimated 125.9 kbit/s and decoded
DATA in a modeled test but did not complete within the bounded quiet-search
run. A modeled cable-identity 64-QAM trial delivered 1,000,000 authenticated
bytes over 172.89 seconds of input, with 152/152 LDPC frames, 5.02 seconds of
synchronous receiver service and 0.91 seconds peak replay-modeled backlog. It
used 25 dB, the 100 ppm / 0.5°/√s crystal declaration and no spread. Another
60 kB trial passed at 36 dB. A matched 1 MB omitted-terminal trial decoded
all frames but withheld the source through a noisy tail. Earlier cable-like
and cable-identity 16-QAM trials also passed at several SNRs; those tested
the lower-rate 39.66 kbit/s geometry. See [wire completion
checks](validation.md#fast-wire-and-fm-completion-checks-at-declared-snr).
Continuing DATA and omitted-terminal controls withheld completion. An abrupt
increase from noiseless training to noise only in the quiet tail withheld
completion after 16 seconds; this is a changing-noise availability limitation.
These modeled checks are not a physical-cable or general reliability claim.

### IC-7100 SSB

The **Tested** and **Baseline Generous** labels declare 62 dB over the SSB
reference band of 300–2,700 Hz. The existing Audio cable measurement supplies
the 62 dB reference level. The IC-7100's 2.4 kHz SSB filter defines the nominal
bandwidth. Usable SNR through that radio still depends on its filter response,
gain, interference, propagation and oscillator error.
[Cable interruption validation](validation.md#three-second-audio-cable-interruptions) ·
[Icom IC-7100 specifications](https://www.icomjapan.com/lineup/products/129/).

The **Expected** choices are listed in this order.

```text
Manual
Auto: Tested 62dB SNR 2.4kHz bw
Auto: Baseline Generous 62dB SNR 2.4kHz bw
Auto: Generous -00%bw 60dB SNR 2.4kHz bw
Auto: Generous -00%bw 50dB SNR 2.4kHz bw
Auto: Generous -00%bw 40dB SNR 2.4kHz bw
Auto: Generous -00%bw 30dB SNR 2.4kHz bw
Auto: Generous -00%bw 20dB SNR 2.4kHz bw
Auto: Generous -00%bw 10dB SNR 2.4kHz bw
Auto: Generous -05%bw 0dB SNR 2.4kHz bw
Auto: Generous -05%bw -10dB SNR 2.4kHz bw
Auto: Generous -05%bw -20dB SNR 2.4kHz bw
Auto: Generous -05%bw -30dB SNR 2.4kHz bw
```

All use the same SSB reference band. Baseline Generous applies the common
4 dB ambient noise reserve, 51 dB signal-to-residual-error ratio and 5%
frequency-response loss. The four lowest numbered choices add five
percentage points of frequency-response loss. Every Fast spread remains
in the SSB dropdown, including **Acoustic worst 0.5Hz 35ms**. The selected
spread still constrains the waveform. The menu disables an Expected choice
when the selector finds no admitted geometry.

With spread **None** and a clean oscillator declaration, Tested uses
prefix-free 1024-QAM OFDM at rate 8/9. A 32,768-point transform at 48 kHz
gives 1.465 Hz tone spacing across 300–2,700 Hz. Staggered pilots track
gain, phase and delay across the receiver passband. **Force Disable**
uses single-carrier 1024-QAM at 1,900 symbols/s with a 0.10 roll-off and
about 155 Hz left at each passband edge. The compact 4-QAM paths trade
bandwidth and symbol rate for sensitivity at lower Expected settings.

For shallow diffuse paths, Auto can use prefix-free 4-QAM OFDM with an
8,192-point transform and 5.859 Hz tone spacing. The receiver fits the
channel over overlapping samples and interleaves the code across time
and frequency. The four-bin fitting comb doubles the DATA tones from
102 to 204 while keeping the held marker bank. Its signed response
aperture is 1,024 samples on either side of the FFT origin.

The single-observation calculation charges the rectangular-window
leakage bound `(π²/3)(σ/spacing)²` against symbol energy and adds it to the
noise budget. Here `σ` is half the declared Doppler width after margin.
Auto checks the resulting budget, the held marker count, carrier loss,
and a Rayleigh square-QAM decision bound. For 16- and 64-QAM it also
budgets pilot fitting error based on the mean reciprocal power of a
unit-energy constellation point. These higher orders use two interleaved
half-rate LDPC frames per row. Shallow paths with faster Doppler can
favor 500-, 750-, or 900-baud single-carrier 4-QAM when the pilot
interpolation, delay and symbol-energy bounds also pass.
The automatic 900-baud SSB waveform uses a masked RS(80,20) opening
nonce for added protection against short fades. It adds 128 opening
symbols, with the same DATA rate and preamble minimum. Both endpoints
need a release that uses this wire-profile identity.
[Diffuse SSB validation](validation.md#fast-ssb-higher-throughput-under-spread).

With **Acoustic worst**, the 16,384-point transform gives 2.93 Hz tone
spacing. Independently masked 4-QAM observations spread coded evidence
across time and frequency. At larger delay or Doppler, Auto can use four
simultaneous 125 Hz binary FSK pairs at 15.625 symbols/s with an interleaved
code. Eight pairs are available at shorter delay and sufficient signal
energy per pair. One pair remains available when the link budget favors fewer tones
or OFDM is forced off. See the measured [SSB validation](validation.md#fast-ssb-sustained-throughput-and-fixed-passband-tests).

Supported protected SSB QAM choices reuse the cable's systematic
cross-cycle code. Coding-cycle duration and the scheduled post-interruption
marker opportunities determine the number of repair rows. The stationary
Tested OFDM choice has 30 DATA rows and two repair rows with 64,800-bit
LDPC frames at depth two. The shallow-spread single-observation OFDM
choice also sends repair rows. At 64-QAM the schedule reserves a third
row to cover fading in addition to the modeled three-second outage.
Slow tracked 4-QAM rows that span at
least 60 seconds cover a three-second interruption inside the inner
code. The receiver uses the timed
positions of missing rows to reconstruct them after tracking returns.
Reacquisition uses the continuing sample clock and local observations.
Framing dimensions and physical completion remain governed by the matching
local waveform. [Cross-cycle erasure protection](fast-capacity-codec.md#audio-cable-cross-cycle-erasure-protection).

### IC-7100 FM

The Tested and Baseline Generous choices use the reported 62 dB audio-cable
reference over 2.4 kHz. Expected describes modem input audio, including when
it comes from an FM discriminator. RF carrier-to-noise and recovered audio
quality depend on deviation, receiver filtering and the link. [FM channel model](channel-models.md#ic-7100-fm-qualification-paths)

The spread choices are **None** for direct or line-of-sight operation and
**HF Best** for the 0.1 Hz, 0.5 ms terrestrial declaration. For scale, 30 m of
excess path length is about 0.1 µs of excess delay. Common satellite RF Doppler
still has to be tracked by the radio. [AMSAT frequency corrections](https://www.amsat.org/wordpress/wp-content/uploads/2018/01/Getting-Ready-for-Fox-1D.pdf#page=7)

Auto uses the recovered audio passband from 300 to 2700 Hz. The stationary
choice uses 1024-QAM with rate-8/9 LDPC. It shares the cable and SSB
per-tone equalizer and staggered held verification comb on a 1.465 Hz lattice. HF Best uses the
prefix-free SSB tracking lattice with 5.859 Hz spacing, 64-QAM and
half-rate LDPC at the Tested reference. The denser masked pilots give
the local receiver samples for channel, timing and sample-clock tracking.
Both routes use the same outer symbol masking, timing, framing and physical
completion as their corresponding native Fast receiver families.

Generous reserves 4 dB of reference noise, 51 dB of signal-to-error ratio
and 0.1% bandwidth loss before carrier rounding. The 40, 30, 20 and 10 dB
profiles use this same reserve. The 0, −10, −20 and −30 dB profiles add one
percentage point of bandwidth loss. The selector uses the Tested waveform
as the rate ceiling and considers the surviving-data and held-marker budgets,
finite LDPC decision targets and servo bounds. Compact single-carrier
4-QAM is available on links too weak for the OFDM fit. Menu choices outside
the implemented sync and decoding envelope are disabled.

Supported OFDM profiles spend cross-cycle parity on local sample-clock
recovery after a half-second DATA interruption plus two transform intervals.
The protection group is sized for sustained transfer. Compact low-rate
profiles use the inner code and their own local tracking geometry. See
[FM simulation results](validation.md#fast-ic-7100-fm-audio-and-repeater-checks)
and [cross-cycle erasure protection](fast-capacity-codec.md#audio-cable-cross-cycle-erasure-protection).

### Speakers / microphone

Ordinary Speakers/microphone Auto selects the standard 16-QAM OFDM geometry
with rate-8/9 LDPC at 20 dB and above if the margin-adjusted audio oscillator
declaration is at most 100 ppm and 0.5°/√s with no separate RF contribution or
declared spread. Speakers/microphone · short retains its latency-oriented
selection. [Matched acoustic results](fast-acoustic-ofdm.md#strong-signal-auto).

At 3 dB, full-acoustic Auto uses 4-QAM OFDM, rate 3/4 and one 64,800-bit
frame per fixed coding cycle. Its 60-byte private estimate is 40.71 seconds
and its large-transfer estimate is 7.81 kbit/s. The earlier 4-QAM rate-2/3,
depth-two geometry took 51.46 seconds and estimated 7.43 kbit/s. Full acoustic
still retains its 20-second training and scored quiet. Two seeded native
flat-noise checks each recovered both public text and a private 1 KiB file at
0, 3 and 6 dB with the declared crystal oscillator. The same two seeds failed
to acquire the initially proposed 16-QAM half-rate waveform at 0, 3, and 6 dB.
In a separate 48 kHz speaker/microphone run the 3 dB preset delivered 18
public text bytes exactly and completed after physical quiet in 39.63 seconds.
This measured one audio route with no injected channel noise and does not
establish room-wide reliability.

At 3 dB the short-acoustic Auto preset uses 4-QAM, half-rate OFDM with
4096 useful samples and a 512-sample prefix. A predeclared flat-AWGN cohort
recovered all 29 private 60,000-byte files, each spanning 292.779 seconds
and 2,110 LDPC frames, with physical completion and no failed frames. Seeds
were the first eight SHA-256 bytes of `2026-12-01-fast-short-snr3-no-extra-v1:I`
as a big-endian integer for `I` from 1 to 29. The modeled oscillator and
spread were off. Its one-sided exact 95% lower
success bound is 0.902 for this modeled stratum. A separate physical audio
run recovered 19 public text bytes in 10.825 seconds, with no injected noise.
Two more 60,000-byte private transfers passed at the same modeled SNR with
100 ppm clock and 0.5°/√s phase declarations. Seeds 82759 and 82760 realized
−2.315 and +93.017 ppm, respectively, with 2,110 decoded LDPC frames each.
The tested 16-QAM candidate failed acquisition at 0 and 3 dB, and a 4-QAM
rate-3/4 candidate failed LDPC frames on one of two selected seeds at 3 dB.
The selected half-rate waveform passed public and private controls on both
seeds. Broader device and channel reliability remains unmeasured.

At 10 dB on the same local audio route, the 4-QAM short-frame preset failed
one of 11 LDPC frames at 15% playback gain and withheld the source. At 30%
gain it recovered the exact text with 22 decoded frames. Capture peaks were
0.044 and 0.063, respectively, with no clipping. An earlier 16-QAM rate-2/3
candidate at 15% acquired but did not finish. These are separate physical
runs and do not quantify their true received SNR or failure probabilities.
The standalone SSB presets include intermediate SNRs between the lower
GUI choices and the 62 dB reference. The configured oscillator and spread
still participate in admission and rate selection. Icom's HF preamp-on
specification quotes a typical 0.15 µV sensitivity at 10 dB S/N in 2.4 kHz.
At the same noise level, 40 dB
S/N would require a signal 31.6 times larger in voltage, about 4.7 µV.
Local and atmospheric noise, AGC, RF linearity and receiver filtering can
change the actual SNR. [Icom IC-7100 specifications](https://www.icomjapan.com/lineup/products/129/).
The acoustic defaults are rounded values from the local room measurements.
They are estimates for the selected acoustic waveform and playback gain.
Changing rooms, hardware, gain or background noise changes the received SNR.
[Room measurements and validation](validation.md#fast-acoustic-room-presets).

Some presets narrow bandwidth. SNR remains referenced to **total received
signal power divided by noise power in the original band**.
With flat noise density and unchanged total signal power, selecting a band
`B_selected` from `B_reference` gives

```
SNR_selected_dB = SNR_reference_dB + 10 log10(B_reference / B_selected)
```

At negative reference SNR, a suitably narrow QAM band can still have positive
SNR. A real speaker or radio may have different gain and noise in
the selected band; movement, resonances, fading, distortion and interferers
can invalidate this white-noise model. The UI displays both bandwidths. A
numerical value can still be rejected if its resolved profile fails the
separate admission screens; it does not force Auto to choose a very weak
waveform.

## Current signal-level and rate admission

Expected SNR is converted using the original reference bandwidth and flat-noise
assumption to the declared C/N0. The active FSK numeric engineering floor is
40.5 dB-Hz, equivalent to +6.698 dB in the 2.4 kHz SSB/FM reference band and
−1.930 dB in the 17.5 kHz short-acoustic reference band. A 0 dB
short-acoustic input to the standalone resolver passes the signal-level
floor for either single-group FSK mode.
At 31.25 symbols/s the FSK floor corresponds to 25.55 dB per symbol.
The tracked 250-symbol/s QPSK floor of 53.80 dB-Hz corresponds to 29.82 dB
per symbol. These declared floors come from each waveform's synchronization
and channel-tracking requirements. They compare different baud rates and
cannot be used as a comparison of ideal FSK and QPSK sensitivity.
A known −6 dB short-acoustic input falls below the FSK floor. The same
engineering floor applies before source access for known simulated and API
signal levels. Developer waveform edits with **Tested** selected keep its
SNR as an admission bound. Actual live C/N0 requires a measurement.

For coherent QAM/OFDM candidates, the optimistic Gaussian capacity check uses
the exact asymptotic source-information rate over complete coding cycles,
including recurring markers, pilots and codeword padding. A candidate whose
rate reaches that capacity is rejected. A separate
zero-spread square-QAM screen uses ideal coherent nearest-point decisions in
AWGN. With constellation size `M` and linear `Es/N0` equal to `g`, the ideal
correct-symbol probability is
`[1 - (1 - 1/sqrt(M)) erfc(sqrt(3*g/(2*(M-1))))²`. Fast rejects settings
at or below one-half under this model. The screen uses the occupied symbol
rate or OFDM useful-bin rate to convert the declared `C/N0` to `Es/N0`.
The existing separate
marker screen requires more than 13 dB symbol Es/N0 for ordinary
single-carrier profiles and more than 6 dB for short-acoustic/OFDM acquisition.
Complete-transfer qualification still requires actual tracking, FEC and
physical completion under the declared channel conditions.
[Square QAM error probabilities](https://link.springer.com/article/10.1186/1687-1499-2012-303).

The Fast GUI reports the theoretical Shannon–Hartley capacity over the chosen
waveform's occupied bandwidth. The calculation carries the channel's Auto
Expected SNR into the selected band using the same received signal power
and flat noise density. Manual waveform settings use the same calculation.
[Shannon's AWGN capacity result](https://doi.org/10.1002/j.1538-7305.1948.tb01338.x).

## Current diffuse-channel rule

Every nonzero configured or injected delay/Doppler spread is treated as
diffuse. Native simulations use Gaussian-scattered paths as a reproducible
model of that condition. The simplified two-path tests give evidence for
their fixed path powers and Doppler spectra. They leave coverage of other
diffuse path distributions and nonstationary HF conditions open.
[ITU-R F.1487](https://www.itu.int/rec/R-REC-F.1487-0-200005-I) ·
[SSB channel-model research](../_ref/algorithms-fastModem/fast-ssb-gaussian-observability.md#qualification-boundaries-for-higher-order-radio-qam).

IC-7100 SSB can select narrow tracked 4-QAM (QPSK) or 16-QAM under a
supported spread declaration. HF Typical (0.5 Hz / 1 ms) uses 250 symbols/s
for both orders. HF Common (1 Hz / 2 ms) uses 175 symbols/s for QPSK and 125
for 16-QAM. The half-rate 16,200-bit profile uses a 1,500 Hz carrier,
0.10 RRC rolloff, and a 16-symbol pilot word after every 16 DATA symbols.
The relative audio clock bound is 100 ppm nominal with zero separate RF
offset. The 175-symbol/s admission is limited to the Common geometry after
clock scaling. The 125-symbol/s 4-QAM geometry supports up to 3 ms of
differential delay and 1.5 Hz of Doppler width after margin. Other tracked
SSB rates use margin-adjusted limits of 2.01 ms, 1.01 Hz, `DR ≤ 0.26`, and
`B/R ≤ 0.0081`.
In the 2.4 kHz reference band the SNR floors are 20 dB for QPSK and 26 dB
for 16-QAM. With the earlier 256-symbol-marker waveform, the expected sustained
public payload rate moved from
65.5 to 84.3 bit/s in HF Common and from 93.6 to 168.6 bit/s in HF Typical.
The QPSK rate includes a 256-symbol marker and 1,024 pilot symbols alongside
1,024 DATA symbols per interval, then LDPC and Reed–Solomon overhead.
Actual short-file goodput also includes startup and the physical quiet tail.
[Native SSB validation](validation.md#fast-ssb-higher-snr-and-tracked-16-qam).

Both acoustic profiles use the tracked single-carrier QAM geometry at 250
symbols/s and 4 kHz for up to 1 ms of differential delay and 0.5 Hz diffuse
Doppler, with 100 ppm nominal relative audio clock, 0.5°/√s phase diffusion and
zero separate RF offset in the qualification. The admission floors are 53.80
dB-Hz for QPSK and 59.80 dB-Hz for 16-QAM, equivalent to about 11.37 dB and
17.37 dB in 17.5 kHz. Separate modeled cohorts at 11.38 dB and 17.38 dB each
completed 29 of 29 multi-minute transfers. **Force Disable** uses the applicable
single-carrier geometry. **Auto** can choose acoustic OFDM when the declaration
fits one of its bounded geometries at the selected Expected SNR.
[Native acoustic validation](validation.md#fast-tracked-acoustic-qam-with-mild-spread).

Acoustic OFDM Auto chooses FFT spacing, pilot density and receive memory from
the declared Doppler and delay after margin. It keeps Expected SNR in the original band.
When the declaration or selected SNR falls outside these OFDM configurations,
Auto checks the other applicable receivers. Live selective AM remains unsupported.
[Adaptive OFDM geometries](fast-acoustic-ofdm.md#timing-selected-by-declared-spread).

The current catalog contains `4-31.25spacing_31.25rate-FSK` and
`2-62.5spacing_31.25rate-FSK`. Both run at 31.25 symbols/s. The four-tone
mode uses 31.25 Hz spacing and two-tone uses 62.5 Hz. The acoustic catalog
also offers `2-125spacing_15.625rate-FSK`. The former radio and wire
OFF-aperture projection included multipath trim, clock error, both converter
supports, ramps and rounding. It compared the wanted-tone lower
bound `R` with the strongest individual competing-tone upper bound `C`, never
the sum of competing tones. Four-tone admission required `R − C ≥ 0.375` and
`R ≥ 0.75`. Two-tone admission required at least 3:1 against the strongest
competitor and `R ≥ 0.75`. The earlier work check could tighten those limits.

For **HF Moderate 10 Hz / 6 ms**, Auto selects parallel FSK for **Speakers /
mic · short** and 62.5 Hz prefix-free 4-QAM OFDM for **Speakers / microphone**.
The respective preset SNRs are 22 dB and 25 dB in the 17.5 kHz reference band.
The declaration reserves at least 40 seconds of training. Force Disable OFDM
leaves a single-group binary option. Its public source rate is about 2.26 bit/s
before startup, physical quiet and compression.
[Operating results](validation.md#fast-short-acoustic-hf-typical-and-hf-moderate-retest).

In ideal white noise, orthogonal noncoherent 2-FSK needs about 10.94 dB
of energy per bit over noise density for a raw bit error rate of 0.001.
Coherent QPSK, which is 4-QAM, needs about 6.79 dB at the same raw
error rate. Expected SNR uses power over the channel reference bandwidth
and also depends on the bit rate. The measured fading, acquisition and
physical completion floors govern Fast's operating decisions.
[Gallager, MIT OCW](https://ocw.mit.edu/courses/6-450-principles-of-digital-communications-i-fall-2006/f8ed1cb4abc0b50d10c0e5974c1875ce_book_9.pdf) · [Goldsmith, Stanford](https://web.stanford.edu/class/ee359/doc/WirelessComm_Chp1-6_Dec182019.pdf)

The former 48 kHz SSB FSK receiver completed 29 of 29 modeled long transfers per mode
at 20 dB over the 2.4 kHz reference band, using the 7.074 MHz oscillator model.
Four-tone FSK used 31.25 Hz spacing in HF Common. Two-tone FSK used 62.5 Hz
spacing in Aurora Best. Each trial required exact authenticated content and
scored physical quiet. Each stratum gives a one-sided 95% lower success bound
of 90.19% for its modeled population. Earlier zero-RF holdouts covered two-tone
HF Typical and Common and four-tone HF Common at the retired 125 Hz spacing.
Tracked SSB QPSK has separate scoped evidence at 125 and 250 symbols/s with a
20 dB expected signal level. [Current radio FSK validation](validation.md#fast-3125-hz-four-tone-fsk-and-receive-timing--30-november-2026).

The paired historical finite-Gram receipt admitted two-tone HF Worst. The
earlier service preflight required timing reserve greater than
`D/2 + converter support + 6 s × declared_relative_clock` because the earliest path may be
unobservable. At 100 ppm it rejects that geometry; full native 20 dB trials
also failed DATA/RS and scored no quiet. The GUI disables unsupported FSK
choices under the selected assumptions. [Four-tone validation](validation.md#four-tone-fsk-timing-holdover),
[two-tone validation](validation.md#fast-bounded-startup-and-synchronization--30-november-2026).
Historical four-OFF schedule checks passed clean fixed-interval plain/typed
roundtrips for seven former modes, three strict timing cases and source-codec
controls; seed-461 stationary/interior white/colored and terminal-noise-rise
controls also completed on actual quiet. Those controls do not qualify either
current mode. Weak episodes retained bit errors/erasures and are not
coded-transfer qualification. A fresh
137-sample-prefix noisy 16-wide case initially failed timing by 343 samples
because the local window excluded the true origin; the matched union-window
repair now passes that input at 17 samples. Clean zero-prefix and noisy
7679-sample-prefix controls also pass within 31 samples. All results remain
bounded; their exact provenance and earlier
failures are retained in the [native compatibility record](../_ref/algorithms-fastModem/fast-fsk-compatibility.md).
The former SSB and FM calendar used four OFF symbols, eight sync symbols
and up to sixteen DATA symbols per group. Its fixed intervals contain 1,792 symbols
(57.344 s) for four tones and 3,584 symbols (114.688 s) for two tones. The
18-symbol public synchronization word follows the 40-second lowest-tone
settling interval, so these body counts are not full transmission airtime.
Physical completion required six seconds of scored quiet. The final historical
tail reserved one quarantine group, two OFF-reference rebuild groups, four
two-group units for minimum quiet, and six more two-group units for interrupted
scoring. With 28 symbols per group at 31.25 symbols/s, this is
`(3 + 2*(4+6))*28/31.25 = 20.608 s` before clock/support guards. The former
four-unit budget was 9.856 seconds; an intermediate six-unit estimate was
13.44 seconds. Both predate the current ten-unit reserve. These are schedule
calculations, not measured service or a throughput qualification.
Current FSK uses the same continuous constellation tone calendar across
profiles. Each group contains 28 known tones and 16 DATA tones. RF FSK uses
short independent tone projections with delay, Doppler and oscillator limits.
[Current FSK format](fast-mode.md),
[current qualification](validation.md#fast-constellation-fsk-termination).
The independent Doppler/delay dropdown orders **HF typical 0.5Hz 1ms**,
**HF common 1Hz 2ms**, then **HF moderate 10Hz 6ms**. HF common 1Hz 2ms is the
SSB default. The published 10 Hz / 3 ms high-latitude-moderate comparison
point is no longer a Fast preset. FT8 is a protocol, not a propagation label;
its decoder results do not transfer to Fast. See [channel models](channel-models.md) and the
[diffuse-FSK research record](../_ref/algorithms-fastModem/fast-diffuse-fsk-policy.md).

The older measurements below apply to their stated waveform and source geometry.
The current admission rules above govern nonzero spread.

## Selection and limits

From 30 dB up to the high-SNR reference, the standalone clean SSB presets can use
64-QAM, rate-3/4 LDPC at 750 symbols/s and 0.50 rolloff. Admission to this Auto
tier requires at most 100 ppm nominal relative audio clock, at most 0.5°/√s of
baseband phase diffusion after margin, and zero differential RF oscillator
contribution. The resulting occupied bandwidth is 1,125 Hz. Its modeled
steady keyed payload is about 1.18 kbit/s. Receiver tests covered several
minutes at the entry SNR. [Clean SSB validation](validation.md#flat-ssb-64-qam).

Acoustic capacity single-carrier presets transmit addressed training and
timing words for clean acoustic operation.
Speakers/microphone and Speakers/mic · short default to **None 0Hz 0ms** for
Doppler/delay and **None** for selective AM. IC-7100 SSB defaults to
**HF common 1Hz 2ms** with selective AM set to **None**. The separate
selective-AM dropdown retains its existing None, slow, fast and Each percentage
choices. In the historical calculation at the then-current
20 dB IC-7100 SSB default with 10 Hz / 3 ms diffuse bounds, 100 ppm, 0.5 degree
phase assumptions and zero RF shift, the earlier partial-Gram calculation
selected 4-62.5spacing_6.25rate-FSK with J=2,
rank 10, R≈0.783 and C≈0.100. An earlier shared-reference Auto calculation
selected 16-62.5spacing_6.25rate-FSK with J=1/rank 6 at RF 0 and 30 MHz.
An intermediate work-cap preflight then proposed 4-wide FSK at the RF 30 MHz,
48 kHz point, but the final frozen cap rejects that tuple before PCM. Neither
calculation establishes admitted RF30 reception. The
older 20.5 dB rejection is for a different converted route and is not the
current public gate. Public FSK v2 binds immutable nominal `wireFs` and a
44.1 kHz minimum native hardware rate; native capture retains its actual
`actualFs` and does not rewrite it to `wireFs`. Earlier raw 44.1/48/96 kHz
reference checks supported 20 ms/J=1; a converted 48 kHz check supported only
5 ms/J=2. These were route-specific geometry checks, not current-mode service
results. See [Fast mode](fast-mode.md) for the peer/WAV sample-rate contract.
The 40.5 dB-Hz FSK numeric floor is applied after conversion from the original
reference bandwidth; it is not the same as the optimistic Gaussian capacity
bound or the conservative marker screen for QAM/OFDM. Numeric Expected SNR is
converted using
its reference bandwidth, and known simulation/explicit GUI declarations are
rejected before source access below this admission boundary. The GUI keeps the
Tested assumption when a Developer edit sets a manual waveform with **Tested** selected.
Actual live C/N0 requires a measurement. The 20.5 dB rejection is historical
evidence specific to a converted-48-kHz/rank-one alternative route
(`local-evidence/fast-fsk-ordered-auto-hf-check.txt`). Preserve the route-specific
negative result without treating it as current-mode performance.
Earlier synthetic probes using prior 16-wide geometry recovered exact text
and physical quiet at RF 0 and 30 MHz. The RF 30 MHz case incurred a
76.944-second receiver push against a roughly one-second live FIFO, so it was
not a real-time pass. This does not qualify current modes; see
[validation](validation.md#fast-channel-defaults-and-receiver-consolidation--29-november-2026).
For actual unknown input, the former −10 dB four-wide case acquired but
retained a 3,840-tick timing hull against a 961-tick radius, emitted no DATA
and did not complete; a clean control for the former 256-tone catalog mode
passed. Synthetic ideal-ON
results are conditional historical research evidence, do not transfer to
unknown PCM, and are not exposed through an operating input-model opt-in.
The −10 dB unknown-input point is unsupported and outside the intended cheap
synchronous scope; it is not a promised weak-signal campaign. A prior RF 30 MHz
diffuse trial used 16-wide FSK and incurred a 76.944-second receiver push; it
does not qualify either current catalog mode. The former RF30 4-wide check
failed the one-second push budget (1.874422377 s maximum push, 1.958 s receiver
work) under the old geometry. Its old `2^17` cap decision is not a current-mode
measurement. The former 7.074 MHz, 20 dB Auto 4-wide point passed one modeled
two-interval service smoke under that geometry, not hardware or broad service
qualification; see [validation](validation.md#fast-channel-defaults-and-receiver-consolidation--29-november-2026).

The previously measured QAM marker geometry and decoder limits below describe
the legacy implementation. They do not establish current diffuse-channel
admission, physical absence safety or complete-receiver CPU capacity.

The former QAM SSB capacity format used sixteen-symbol fine pilots per sixteen
payload symbols and a fixed 256-symbol public marker every interval. Its v6
profile identity binds the marker length and cadence. The first 64 marker
symbols retain the independent acquisition aperture. Native marker-contract
and radio regressions have exercised the new geometry, including the extended
transmitted public word. Focused native public/keyed legacy-QAM roundtrips on the former HF test
setting and fixed acoustic continuation controls passed. These do not qualify
diffuse-FSK reception. These bounded checks do not
establish general fading reception, safe absence decisions or complete-receiver
CPU capacity.

The public interval-callback constructor delegates to the canonical Fast
receiver dispatch and shares its acquisition and demodulation selection. Only
the typed feedback path can provide a validated coding receipt. Current
single-carrier QAM uses one coherent receive path with bounded acquisition and
tracking; it has no competing dense/sparse acquisition race or historical
search fallback. OFDM retains waveform-specific processing for its distinct
block geometry and pilots, and FSK retains its bounded detector. These path
descriptions do not qualify reception across rates, bandwidths, constellations
or channel conditions. Reception remains local and does not negotiate or change
the transmitted format.

The following receiver-admission figures are historical QAM implementation
checks, superseded by the diffuse-channel rule above. Under the former policy,
shared admission checked public constructors and some modeled single carriers
against Doppler-width and recurring-marker bounds. Previous geometry checks
also bounded marker observations and source support for a 25-tap bank, and
allowed separate sparse-only cases. Their menu pass counts apply to those
historical receivers. The current narrow SSB and FSK receivers have their own
admission checks.

The following lower-setting comparisons are historical square-QAM/LDPC results
using estimated 50 MB source throughput and their stated cycle, marker, pilot
and padding overhead. The rows use clean-channel waveform selection. The
current spread QPSK profile has different geometry and tracking.
Injected effects must pass the same preflight as declared expectations before a
simulation or loopback waveform is generated.

The [short acoustic profile](fast-acoustic-short.md) has a clean-channel
Auto allocation for small sources. Its geometry search uses existing 10- and
10.5-second airtime selection heuristics. The default-only clipboard objective
concerns the receiver's actual completion time. At −6 dB, the preset uses
QPSK, rate-2/3 QC LDPC and depth one at 918.030 baud. Its first-source framing
carries salt and protected source in one coding cycle. The 60-byte keyed
estimate is 12.037 seconds including the transmitted quiet budget.
The native seeded `fox` fixture confirmed physical completion after 11.145
seconds of input. Larger sources require more cycles.

At −10 dB, the selected rate is 365.474 baud and the 60-byte keyed estimate is
19.009 seconds. The waveform and quiet budget depend on the locally configured
profile and encoded source. The OFDM training count comes from the profile
and its pre-data time floor. The short profile's OFDM admission requires a
zero spread declaration.
Explicit manual waveforms retain their configured geometry. Reserving 32 bytes
in every v5 short coding cycle makes the first source immediately available to
the code, at the cost of smaller later source areas and more cycles for larger
files.

The short selector uses its decoder and marker screens without adding
an SNR allowance. At 3, 6 and 10 dB, it selects four-point OFDM with
rate-1/2 LDPC. At 0 dB it selects a four-point single-carrier waveform.
Seeds 82759 and 82760 recovered public text and private attachments exactly
at each of those points in flat Gaussian noise with oscillator effects off.
The 3 dB crystal-clock controls are described above. A separate 3 dB private 60,000-byte trial recovered all 2,110
LDPC frames over 292.779 seconds. Proposed 16-QAM OFDM waveforms failed
acquisition at 0, 3 and 6 dB. A proposed 16-QAM rate-3/4 waveform failed
all four 10 dB decoding trials. At 3 dB the proposed four-point rate-3/4
waveform failed both public LDPC frames and one of two private frames at
seed 82759, while seed 82760 passed. The earlier four-point rate-3/4
6 dB preset failed all four holdouts, while its 16-QAM rate-2/3 10 dB
preset passed four. The current selection is based on these bounded
observations.

In a local speaker/microphone check at the 10 dB preset, the selected
648-bit half-rate geometry failed one of 11 LDPC frames at 15% playback gain
and withheld the text. A repeat at 30% recovered the exact text with no
failed LDPC frames. A separate 15% trial of the earlier 16-QAM rate-2/3
geometry acquired but did not finish. A 4-QAM half-rate alternative using a
16,200-bit frame and depth one passed ten seeded 16,384-byte private
transfers at the modeled 10 dB point, but failed to acquire in a 15% physical
room trial. These checks used one physical route and do not establish a
reliable gain threshold or a general room success rate.

Earlier short-profile studies used a 231.130-baud fade cap, different source
framing and two-cycle bootstrap. Their 32.67-second −6 dB `fox` estimate and
roughly 40-second −10 dB half-keyed estimate are retained as historical results,
not current-default timings. Other earlier 10.5- and 12.5-second values were
selection heuristics. The history and its limitations are in the
[short-profile record](fast-acoustic-short.md).

The earlier two-cycle 920-baud −6 dB geometry passed its original GUI cases but
failed the joint noise/HF-worst/65%-AM case. A 9 dB margin at 461 baud passed only the
original case and failed holdouts; an 8 dB margin at 580 baud failed, as did a
diagnostic 1/2-rate, depth-two 920-baud preset. Those prototypes were removed.
A later 231-baud iteration's stock gates passed three fixed joint −6 dB cases
at rate 2/3 and three fixed joint −10 dB cases at rate 1/2. This does not establish joint HF-worst
performance below −10 dB. Calibrated flat/echo checks at −13/−16 and earlier-
geometry physical tests at measured strong signal levels remain separate
evidence; they do not qualify weak acoustic reception. The scoped API, GUI and
simulation contract checks passed 3/3 in that iteration. Ordinary Live `fox`
and default public/keyed text and binary loopback GUI checks passed over the actual speakers
and microphone at measured strong signal levels. An earlier −10 dB-preset
physical alignment failure remains unexplained; those later passes do not
establish its cause or qualify actual weak acoustic sensitivity.
The [validation record](validation.md) gives exact cases and limits.

Earlier acoustic-short iterations used a delay/Doppler path at 180–800 baud and
a separate coherent acquisition extension near 90 baud, with a repeated
64-symbol sequence to resolve long-startup CFO aliases. These are historical
receiver configurations and do not describe a second current receive path or
current low-rate admission. Current single-carrier QAM uses the shared coherent
path and rejects rates below 64 symbols/s. The dated results below retain the
original range, frequency-offset and qualification limits.
The local presets never use measured link SNR to adjust transmit power or
symbol rate; both peers must use matching settings. Use the current
transmission estimate for the selected waveform and actual source. Historical
920- and 231-baud timings refer to different source-framing revisions and must
not be substituted for the current estimate.

Low-order decoder thresholds use the archived
[LDPC/QAM margin analysis](fast-acoustic-margin-targets.md); higher-order
thresholds use Gaussian capacity plus a 2.5 dB implementation/shaping allowance.
The sampled radio 64-QAM 3/4 result requires a larger allowance. All
single-carrier searches use these decoder and marker screens directly, without
the former additional 3 dB wire/FM selection allowance. The resulting changed
single-carrier choices have not been qualified as complete whole-message
receivers. These are modeled settings, not statistical error-rate or
whole-file guarantees. Earlier sampled FM results with four pilot words do not
qualify its revised sixteen-pilot waveform.
SSB uses the scoped manual channel qualification described above.

A production-decoder check caught a failure that the capacity approximation
missed: 1,048,576-QAM with LDPC 1/2 failed all four screened frames at 36 dB,
even though its calculated bit information exceeded the code rate. Auto
therefore restricts rate 1/2 to QPSK and 16-QAM; denser half-rate combinations
remain available manually. This is one reason an information bound alone is
insufficient to select a practical mode. The previous single-carrier 36 dB
replacement was 4096-QAM/LDPC 7/9, passing four frames with about 3.46% lower
estimated throughput. The current clean-cable Auto selection uses OFDM as
described above. The then-corrected cable menu settings passed four production-code
AWGN frames each. The [104-frame screen and exact sources](https://github.com/mirage335-colossus/pumpModem/blob/5b343de5ac5a3e33ac404b796c9ade0ba90d9409/docs/validation-data/fast/wire-snr-screen-20260921/README.md)
include deliberate failed candidates and additional nearby points; these
decoder tests do not constitute full acoustic or cable waveform trials.

Current automatic admission applies a marker screen of more than 13 dB
symbol Es/N0 for ordinary single-carrier profiles and more than 6 dB for
short-acoustic and OFDM profiles. These are conservative configuration screens,
not practical sensitivity floors or measured receiver limits. A prior
fade-capped short preset added margin to its 6 dB baseline: about 12 dB
selected-band SNR at −6 dB reference and 8 dB at −10 dB; those values do not
describe the current clean default. Independent acquisition evidence remains
required even when LDPC payload symbols could decode at lower SNR. The
earlier cyclic-prefix OFDM analysis used 256 independently checked marker
signs with at most 16 disagreements for acquisition and 32 for maintenance.
Tracking fits excluded the verification tones. The conditional
independent-fair-sign probabilities for those tests are approximately
`2^-172.84` per acquisition check and `2^-120.36` per maintenance check, not
receiver-wide guarantees. The [integrity analysis](fast-capacity-integrity.md)
distinguishes these from the unchanged accepted-byte integrity bound.

Acoustic presets first consider narrower OFDM. The current FFT and independent
marker design require at least 512 active bins and a 1 kHz configured band.
Below that supported geometry the selector uses a narrow single carrier near
1.8 kHz. Its output amplitude is normalized to preserve the nominal OFDM
average PCM power. Radio keeps its 1.5 kHz carrier. These restrictions cause a sizable
throughput drop at the OFDM-to-single-carrier transition. Acquisition and marker
geometry constrain this transition in addition to payload error correction.

The earlier selector halved each OFDM candidate's interleave depth until its
refresh fit the nominal 13-block, 9.984-second cyclic-prefix interval, or
depth one was reached. The current check uses the nominal cycle's block count
and the emitted block duration. The 13 dB reference geometry remained
unchanged in the earlier experiment. Compared
with the previous depth-eight settings, the affected menu points are:

| Expected SNR | New depth | Refresh interval | Estimated public 50 MB throughput loss |
| --- | ---: | ---: | ---: |
| 6 dB | 4 | 9.984 s | 3.88% |
| 3 dB | 2 | 9.984 s | 7.87% |
| 0 dB | 1 | 10.752 s | 13.84% |

These costs use the exact unencrypted 50,000,000-byte transmission estimate,
including framing and end silence; they are not measured goodput. Still
narrower depth-one presets can exceed ten seconds between refreshes. Manual
depth eight remains available. Restart both peers with the updated application
and reselect matching Auto settings: an older running application retains its
old profiles, and depth is part of the matching wire geometry. The associated
receiver change expands pilot-only timing tracking from ±6 to ±24 samples,
retaining a 0.15-sample search grid. The
[OFDM recovery diagnosis](fast-acoustic-ofdm-recovery.md) records the evidence
and remaining limitations.

Earlier very-low-rate menus permitted single-carrier settings near 1–2
symbols/s, where a 2,048-symbol preamble alone could last many minutes. Those
settings are not current operating choices: coherent single-carrier QAM now
requires at least 64 symbols/s, keeping its 2,048-symbol fit within 32 seconds.
Old airtime and decoder reports at slower rates remain historical, not current
menu or reception qualification. Receivers establish physical completion from
the observed waveform independently of EOF and cancellation.

Narrow carriers also require correspondingly precise frequency alignment.
The presets do not add a wide RF frequency search; a radio offset harmless to
the nominal 2.4 kHz waveform can prevent acquisition at one or two baud.

## Manual timing and CLI

Single-carrier choices report symbols/s, including exact fractional nominal
rates; coherent QAM rates below 64 symbols/s are rejected. OFDM choices report
symbols/s **per tone**, plus block duration. They select FFT size while
preserving receiver equalizer memory and passband. Invalid combinations are
omitted. Changing symbol rate retains QAM, coding rate and depth. An SSB
change outside the fixed short-frame geometry selects the 64,800-bit frame.
Matching explicit settings preserve the short frame, and the Fast details
show the resulting frame size and estimated rate.

With automatic waveform selection, rate **Auto** uses the preset's timing.
With manual settings, it restores channel-default timing for the current
waveform and retains manual coding. Switching channel profiles applies the
entire preset. Reselecting **Auto** in the native desktop dropdown also
restores the current preset. Explicit SNR values support
reproducible command-line use:

```
pump fast-info --profile acoustic --expected-snr -10 --estimate-bytes 100000
pump fast-info --profile ssb --expected-snr 10 --estimate-bytes 50000000
pump fast-info --profile wire --expected-snr 40 --qam 4096
```

Explicit CLI values override the preset independently of argument order.
`--expected-snr` uses the current capacity format. The retired Classic
APSK/convolutional format has no current CLI selection. The JSON report gives `expected_snr_db`,
`snr_reference_bandwidth_hz`, `selected_band_snr_db_assumed`,
`reference_band_shannon_capacity_bps` and `snr_preset_unmodified`.

Matching peers use the current wire identities. Single-carrier SSB uses v7,
the other single-carrier QAM channels use v8, OFDM uses v9 with its v4 OFDM
domain, and FSK uses its v7 domain. The identities bind the addressed framing
and fixed nonce extent. The OFDM receiver equalizer memory is a local setting.

## Verification

Preset regressions cover the entire menu span, valid bandwidths, modeled
throughput below the reference Shannon limit, the SSB short-to-long frame
boundary, training and nonce geometry, exact nominal settings and rate IDs,
overrides, and invalid inputs. Shared
GUI tests cover channel retention, active-transfer controls, mode isolation
and layout. Sampled radio tests and their limitations are recorded in the
[radio profile study](fast-radio-capacity.md). Low-rate DSP tests exercise
streamed audio without allocating a full long recording, including exact
interval recovery and absence completion. In the earlier low-rate validation,
clean 5/15-baud waveforms recovered exact interval bits. A radio −10 dB reference-SNR fixture
uses 16-QAM at 10.935 baud in a 12.0285 Hz band: a complete 64,800-bit LDPC
frame recovers exact source bytes in nine decoding iterations despite raw
bit errors. The same full-band white-noise density continues throughout the
real trailing silence, and EOF does not complete reception. That run processes
1,837.68 seconds of sampled 48 kHz audio with about 1.32 MB of RX workspace.
It tests one corrected frame, not a complete file or a success probability.
Those historical measurements do not qualify the revised receiver or changed
capacity waveform. A canonical acoustic echo continuation regression also
exposed premature completion with an earlier raw-marker cutoff. The revised
geometry-normalized criterion has passed that fixed regression and its matched
one-path control; configuration checks and source-integrity bounds remain
separate from this bounded DSP evidence. Current checks and remaining live-test limits belong in
the [validation record](validation.md). The earlier
[integration logs](https://github.com/mirage335-colossus/pumpModem/blob/5b343de5ac5a3e33ac404b796c9ade0ba90d9409/docs/validation-data/fast/snr-presets-20260921/README.md)
record their source-specific Fast/GUI and native checks.

The reported premature completion at acoustic −10 dB was subsequently
reproduced on a physical speaker/microphone link and corrected. A failed pilot
no longer prevents later good pilots from restoring reception; the narrow
acoustic fallback's unintended 10 dB output-power increase was also removed.
See the [diagnosis and measured comparisons](fast-acoustic-low-snr-recovery.md).

Subsequent [physical cable level calibration](fast-cable-level-calibration.md)
retained amplitude 0.30 for cable and radio single-carrier profiles. Their
settled output power already stays constant as bandwidth narrows; no extra
bandwidth-dependent attenuation was justified by the connected cable tests.
The radio audio waveform was tested through that cable, not through an IC-7100.
