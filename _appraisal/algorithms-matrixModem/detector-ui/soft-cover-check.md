# Native soft detection with Helper and transmitted cover

The end-to-end checks invoke the same native configured-calendar simulation as
the detector mockup. This experiment uses 128 allowed tone positions, all
1,024 words, 1 mW FSK while transmitting DATA, and untouched noise cover when
selected. It exercises a 0.5 Hz full-width, 1 ms excess-delay diffuse profile
and a 1 Hz, 2 ms diffuse profile. These are two-ray controls using the same
path and observation model as the earlier [direct cover sweep](README.md#direct-fsk-under-diffuse-hf-fading).
The receiver has its configured calendar and excess delay. It estimates the
complex tap gains from the received whole-band IQ and the public Helper pilot
frequencies, phases, and amplitude ratio. It never receives the actual path
taps or transmitted cover. The estimated diffuse response is limited to an
identifiable model on the configured receive sample grid.

The pilot branch measures 1,250 and −1,000 Hz baseband pilots in 40 ms
Hann-tapered apertures, with nearby bins estimating the measurement floor.
With a nominal receive grid and declared diffuse width up to 1 Hz, a
bounded longer aperture can fill missing short estimates.
The two-pilot estimate uses the public −3 dB low-to-high power ratio and
does not need the allocated transmit amplitude. Degenerate path separation
and weak pilots remove that branch's evidence before DATA admission. Two
measurements have no redundancy for detecting every mismatched two-ray
model, such as a wrong declared nondegenerate delay or a shifted phase epoch.
The smoke check covers a wrong epoch in the overdetermined flat case and a
singular declared two-tap separation.

Use the native Release build described in [the prototype guide](README.md).

```sh
/tmp/matrix-detector-ui-build/matrix-detector-mockup --check-soft-cover
/tmp/matrix-detector-ui-build/matrix-detector-mockup --measure-soft-cover
/tmp/matrix-detector-ui-build/matrix-detector-mockup --confirm-soft-cover
/tmp/matrix-detector-ui-build/matrix-detector-mockup --measure-high-cover
/tmp/matrix-detector-ui-build/matrix-detector-mockup --confirm-high-cover
/tmp/matrix-detector-ui-build/matrix-detector-mockup --confirm-disturbed-high-cover
```

## Measurement protocol

- At 14 dB nominal FSK word E/N₀ per 64 tones, compare two-copy reception
  between the two diffuse profiles with −7.5 dB cover per 6.25 Hz matched bin.
  Hold FSK power, clipping reference at 100 W and the receiver options fixed.
  Include a moderate cover-off control and a moderate cover-off 100 mW peak
  reference that leaves little usable Helper signal.
- For fixed-power airtime scaling, hold the moderate-profile tone power and
  ambient noise fixed at 8 dB nominal FSK E/N₀ per 64 tones. Compare two,
  four and eight copies of 32 labels, or 10.24, 20.48 and 40.96 s per word.
  Each run continues a single fading process and includes the chosen full
  transmitted waveform, receiver AWGN and DATA isolation. Full capture
  lengths can change the shaped cover sequence even at the same seed.
- Two-copy records have two scheduled words. Longer records have one
  scheduled word. The available samples include the delayed tail and two
  fully quiet logical words. The word can be decided only at the final
  repetition's receipt. Correct closure requires all expected words, no
  additional word in tail or quiet, and two consecutive scored absences.
- Each measurement cell allocates 19 independent beacon-only
  calibration records, 12 independent DATA records and 12 independent
  beacon-only holdout records. A matched, separately fitted threshold per
  method is the largest logical-word statistic across **all** calibration
  records including tail and quiet. Strict exceedance gives a marginal
  predictive budget at most 1/20 per score under exchangeability, averaged
  across possible calibrations. The small holdouts do not certify an
  operating false-admission rate. This is a fixed-budget comparison of
  branches individually and of one selected score, without taking a union
  across independently fitted methods.
- The selected score uses the actual native branch selection. It divides
  the chosen score by its own active cutoff before fitting the diagnostic
  threshold, keeping the statistic dimensionless across branches. The
  actual mockup cutoffs remain separate and are printed as **Active
  cutoffs**. The legacy energy comparison applies to two-copy records
  because its native 64-tone word geometry is unchanged.
- Seeds pair the profile and copy-count comparisons without reusing
  calibration draws as holdouts. The separate seed bases are
  `3574e78132fb4d40` (calibration), `801f9d526b4a2c80` (DATA), and
  `91734ef8a52128c0` (no DATA). Use up to six independent cell workers.
  This test takes no throughput credit for concurrent independent records.
- The longer-aperture run adds a paired 14 dB Moderate control with actual
  1.0 ms delay and receiver-assumed 1.2 ms delay. It also counts wrong native
  Helper admissions for which either covariance or soft energy had a correct
  word above its own provisional cutoff. The smoke check uses Automatic in
  the aligned strong-pilot case and explicitly verifies fallback for a
  singular declared delay while the RF path stays at 1.0 ms.
- Confirmation uses only the two covered 14 dB, 100 W, two-copy cells.
  It freezes each threshold at the maximum from 63 new beacon-only
  records and uses 24 new DATA and 24 new null records per cell. Seed
  bases `d6712e8208c47c00`, `f4953ead78b9f280`, and
  `235fea7bc03c2440` are disjoint from all exploratory draws. The nominal
  marginal matched-null budget is 1/64 per score. Fixed-cutoff null
  holdout results still have limited precision.

The original low-power RF control used −7.5 dB/bin cover. In the first
calibration seed, the 23.829 mW integrated cover and 1 mW FSK peaked at
303.867 mW when sending DATA and at 280.153 mW in the corresponding
beacon-only interval. The 100 mW sampled peak reference could not admit a
pilot in either case. The revised configuration with cover off honored the
100 mW reference, and the full experiment used that lower-power fallback
control. This is a separate physical power-budget limitation.

## Pilot estimator controls

An independent warning-enabled native check generated the canonical Helper
waveform and one 1 mW FSK tone, propagated the sum through each named two-ray
profile, and added complex receiver noise. At 100 W peak reference and nominal
14.7 dB FSK E/N₀ per 64 tones, 126 of 128 DATA cell centers gave valid tap
estimates in each profile. The estimated frequency-response error power
relative to the known response power at the DATA center and edges was
−33.0 dB for 0.5 Hz/1 ms and −35.0 dB for 1 Hz/2 ms. Truth was used only
after estimation for this comparison. The same 1 mW DATA and noise level with
100 mW peak reference and cover off produced zero valid centers. Other
estimator checks passed for missing pilots, flat phase mismatch, a nearly
singular .89 ms excess delay and zero admitted pilot estimates in 8,192 pure
noise apertures per checked delay. The checks do not estimate the probability
of general HF synchronization or any off-calendar acquisition capability.

## Short-aperture estimator results

The preregistered seven-cell campaign took 35.04 s on six independent cell
workers on the local Ryzen 5 PRO 5650U. These results keep the original 40 ms
Helper estimator. The dB figures are nominal per 64 tones, before adding
cover and fading. Numbers below give independently calibrated correct
DATA words except the explicitly labeled native policy.

| Path | Cover | Peak reference | dB/64 | Copies | Legacy energy | Soft energy | Covariance | Helper | Native policy |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Moderate | −7.5 dB/bin | 100 W | 14 | 2 | 0/24 | 2/24 | 10/24 | 23/24 | 19/24 |
| Disturbed | −7.5 dB/bin | 100 W | 14 | 2 | 0/24 | 2/24 | 7/24 | 23/24 | 22/24 |
| Moderate | −7.5 dB/bin | 100 W | 8 | 2 | 0/24 | 0/24 | 1/24 | 7/24 | 4/24 |
| Moderate | −7.5 dB/bin | 100 W | 8 | 4 | — | 0/12 | 0/12 | 7/12 | 6/12 |
| Moderate | −7.5 dB/bin | 100 W | 8 | 8 | — | 1/12 | 5/12 | 11/12 | 9/12 |
| Moderate | Off | 100 W | 14 | 2 | 3/24 | 5/24 | 11/24 | 23/24 | 20/24 |
| Moderate | Off | 100 mW | 14 | 2 | 3/24 | 5/24 | 11/24 | Unavailable | 10/24 |

In the 14 dB covered comparisons, Helper's calibrated null-burst hits were
3/12 for Moderate and 1/12 for Disturbed. With the native policy's provisional
cutoffs the corresponding counts were 1/12 in each profile, with no tail or
physically quiet hits in either profile. Correct closure occurred in 7/12
and 10/12 DATA records. In the 8 dB airtime ladder, the native policy closed
1/12, 6/12, and 9/12 records as copies increased, with no null-burst hit or
incorrect word in those cells. The independently calibrated Helper route
admitted 2, 2, and 0 wrong DATA words in the same ladder. The route's
null-burst counts were 2/12, 0/12 and 1/12 respectively. The hard threshold
and small sample support a sensitivity trend with airtime, with limited
precision for the corresponding dB shift at a fixed reliability.

At 100 mW with cover off, the Helper pilot pair emitted 25.233 mW combined
mean and the auxiliary emitted 2.173 mW mean. The receiver had no admissible
Helper score. Covariance used its configured fading statistics and recovered
11/24 words, with 1/12 null-burst hits. The native policy recovered 10/24,
closed 3/12 and showed zero null, tail or quiet admissions. At 100 W with
cover, Helper used 46.65–47.63 W mean for two or four copies and 46.38–47.55 W
for eight copies. The sampled output respected the 100 W peak reference.
The 100 W pure waveform cases therefore demonstrate improvement per 1 mW of
FSK power under strong auxiliary guidance. The total transmitted energy
includes these much stronger pilots, the 23.829 mW integrated cover and
2.173–2.181 mW mean auxiliary output.

## Longer pilot apertures

The later estimator also uses a 640 ms Hann aperture for declared diffuse
width at or below 0.5 Hz and 320 ms through 1 Hz. It measures 80 ms apart.
It fills only a missing short estimate, requiring each pilot's power to
exceed the nearby floor by 9 dB and a conservative predicted reconstruction
error below a quarter of the measured tap power scale. At most 2,048 samples
of future support are charged in Moderate and 1,024 in Disturbed. The
receiver falls back when fewer than half of a word's tone centers have
eligible pilot estimates.

In the same independent canonical Helper probe, at 100 mW peak reference
and 0.5 Hz/1 ms, the number of valid centers was 0/128 with 40 ms, 13/128 with
the 320 ms candidate, and 50/128 with 640 ms. The latter two response-error
power ratios on accepted centers were −5.4 and −9.6 dB. At 1 Hz/2 ms,
40 ms gave 0/128 and 320 ms gave 24/128 (−10.7 dB). At 100 W, the shorter
aperture already gave 126/128 in each profile. The selected longer aperture
raised it to 128/128 for each and the response-error power stayed around
−33 and −35 dB. The low-power observation shows more usable pilot evidence.
Whether it changes whole-word admissions also depends on how those centers
are distributed among words and how good the inferred phases are.

The final eight-cell native campaign took 39.80 s on six independent
workers. Relative to the short-only version, the covered, matched 14 dB
case gave 22/24 Moderate and 23/24 Disturbed independently calibrated
Helper words. The same cutoffs admitted at least one word in 2/12 and 1/12
beacon-only records. The active policy still recovered 19/24 and 22/24,
with 7/12 and 10/12 correctly closed records. Its one null burst in each
profile had no tail or fully quiet false admission. The cover-off,
high-power case retained 23/24 calibrated Helper and 20/24 native correct
words. The cover-off 100 mW case had no usable Helper score in its 24 DATA
words, though a calibrated Helper score crossed its cutoff on one null
record. The active policy retained 10/24 with 0/12 null bursts.

| Fixed nominal 8 dB per 64 tones | 2 copies / 10.24 s | 4 copies / 20.48 s | 8 copies / 40.96 s |
| --- | ---: | ---: | ---: |
| Native correct DATA words | 4/24 | 6/12 | 10/12 |
| Native correctly closed DATA records | 1/12 | 6/12 | 10/12 |
| Native null bursts with an admission | 0/12 | 0/12 | 0/12 |
| Independently calibrated Helper correct DATA words | 7/24 | 8/12 | 12/12 |
| Independently calibrated Helper wrong DATA words | 1/24 | 1/12 | 0/12 |
| Independently calibrated Helper null bursts with an admission | 1/12 | 0/12 | 0/12 |
| Independently calibrated covariance correct DATA words | 1/24 | 0/12 | 5/12 |

Asking the receiver to assume 1.2 ms for the same 1.0 ms Moderate channel
reduced the independently calibrated Helper recovery from 22/24 to 15/24.
The native policy recovered 11/24 and closed 3/12, down from 19/24 and 7/12
with the matched model. Covariance recovered 9/24 versus 10/24. This
comparison used paired seeds and separate matched calibrations. The
native policy in this mismatch admitted no wrong Helper word, including
none that masked an above-cutoff correct fallback. The loss appeared as
misses. Other plausible delay mismatches remain unqualified.

## Fresh matched confirmation

The two-cell run took 29.08 s on two independent workers. Both use
14 dB per 64 tones, 100 W sampled peak reference, 1 mW FSK DATA,
23.829 mW integrated cover and two label copies. Actual mean Helper
pilot-pair power ranged from 46.09 to 47.92 W.

| Receiver | Moderate correct / 48 | Disturbed correct / 48 | Moderate null bursts / 24 | Disturbed null bursts / 24 |
| --- | ---: | ---: | ---: | ---: |
| Legacy tone energy | 0 | 3 | 0 | 0 |
| Soft energy | 0 | 2 | 0 | 0 |
| Covariance | 9 | 7 | 1 | 0 |
| Helper, independently calibrated | 43 | 42 | 1 | 0 |
| Native active cutoffs | 42 | 42 | 2 | 0 |

The calibrated Helper and native policy had no wrong DATA words and
no tail or physically quiet false admissions. The calibrated version
closed 19/24 records in both profiles. The native policy closed 18/24
and 19/24. The legacy energy branch had one false admission in a
physically quiet aperture of a DATA record in Disturbed. Zero affected
null bursts in an individual 24-record holdout still permits an exact
one-sided 95% upper bound of about 11.7% at that particular fitted
threshold. The 1/64 calibration statement concerns the marginal
predictive distribution of a newly fitted threshold under the matched
null and cannot certify low on-air false admission. This campaign
measured receiver DATA outcomes. No passive observer or interference
perception test accompanies it.

## High-cover stress check

At +10 dB cover per 6.25 Hz bin, the emitted cover was 1,340 mW in each
case. The FSK tone remained 1 mW, the sampled peak was no more than
100 W, Helper pilot-pair mean ranged from 19.74–25.67 W, and the
auxiliary mean was 2.173 mW for two copies and 2.181 mW for eight.
This comparison uses the Moderate path, 26 dB nominal ambient-only FSK
E/N₀ per 64 tones and the tested Automatic policy without fitting any
thresholds on these draws. DATA and no-DATA bases
`f2e476bd1605ad40` and `49683ae7b40e13c0` are separate from all
−7.5 dB cover and cover-off tests.

| +10 dB/bin | Correct / wrong / absent DATA words | Correct closure | Beacon-only burst false admissions | Tail | Fully quiet |
| --- | ---: | ---: | ---: | ---: | ---: |
| 2 copies | 3 / 13 / 0 | 0/8 | 8/8 | 2/16 | 1/32 |
| 8 copies | 5 / 3 / 0 | 5/8 | 8/8 | 0/16 | 0/32 |

Both cells selected Helper for every active word. There was no wrong
Helper admission for which either fallback had the correct word above
its own provisional cutoff. The test took 11.64 s on two independent
workers. Extra energy helped word selection but the provisional
admission policy failed under the BeaconOnly background, including
all eight eight-copy holdout records. These results preclude a
reliable +10 dB/bin operating claim. Received cover remains intact at
every score, and no observer or perception result follows from this
test.

The independent repair confirmation retains these +10 dB/bin settings and
uses 12 fresh DATA and 12 fresh BeaconOnly records per copy count. The DATA
and no-DATA seed bases are `050c32aa68a87d00` and
`d97f112b384a2600`. Another eight-copy case keeps the physical path at
1 ms and tells the receiver to assume a singular two-pilot delay of
2/2250 s. This has the same transmitted waveform as the aligned
eight-copy case and forces the receiver to fall back. The assumed delay
also enters the covariance model. The check requires every logical word
to leave the Helper score unavailable in this cell. A same-sized 14 dB
per 64 tones case with two copies, cover off and the same 100 W peak
reference checks clean reception. All four cells run the native Automatic
policy with its existing thresholds. Receiver estimates use each record's
IQ. No detector policy parameter is tuned against the confirmation draws.

### Received-spectrum normalization repair before the final evidence cap

The repaired soft receiver estimates a floor consisting of an ambient
term and a term scaled by fitted pilot channel gain squared when the
received DATA-bin powers support that relation. The estimate uses
conditional medians and the received pilot amplitudes. When that fit is
unavailable and a resolved spectral shape is present, overlapping DATA
band medians supply a local noise estimate. The estimates scale the
detector's projection and weight calculations. They keep the original
received cover and need neither its key nor a supplied disturbance power.

The paired causal check reran the original high-cover seeds, waveform
settings and active cutoffs on the repaired receiver. It took 12.05 s on
two workers.

| +10 dB/bin after repair, original seeds | Correct / wrong / absent DATA words | Correct closure | Beacon-only burst false admissions | Tail | Fully quiet |
| --- | ---: | ---: | ---: | ---: | ---: |
| 2 copies | 1 / 0 / 15 | 0/8 | 1/8 | 2/16 | 1/32 |
| 8 copies | 7 / 0 / 1 | 7/8 | 0/8 | 0/16 | 0/32 |

The repaired two-copy route primarily missed weak words. At eight
copies the same fixed-power setting gained enough evidence for most
of the words in this paired test. The absence of errors and false
admissions in eight records has limited precision and does not give a
general +10 dB/bin sensitivity threshold or a field reliability claim.

### Fresh repaired confirmation

The four-cell run took 21.45 s on four independent workers. Mean Helper
pilot-pair power ranged from 20.60 to 25.81 W under high cover and was
50.48 W with cover off. In the singular-delay control transmission
and propagation were the same as in the aligned eight-copy run, and
the receiver did not produce any Helper score.

| Condition | Correct / wrong / absent DATA words | Correct closure | Beacon-only burst false admissions | Tail | Fully quiet |
| --- | ---: | ---: | ---: | ---: | ---: |
| +10 dB/bin, 2 copies | 1 / 0 / 23 | 0/12 | 0/12 | 1/24 | 0/48 |
| +10 dB/bin, 8 copies | 10 / 0 / 2 | 9/12 | 0/12 | 1/24 | 0/48 |
| +10 dB/bin, 8 copies, singular declared delay | 0 / 0 / 12 | 0/12 | 0/12 | 1/24 | 0/48 |
| Cover off, 14 dB/64 tones, 2 copies | 21 / 0 / 3 | 8/12 | 0/12 | 1/24 | 0/48 |

At +10 dB/bin, the eight-copy case delivered words with aligned, strong
Helper. The unavailable-pilot case kept the false admissions down
and missed every DATA word. This identifies a sensitivity dependency
on usable phase estimates. The fresh null holdouts have a one-sided
exact 95% upper bound of about 22.1% even when zero of 12 burst false
admissions are observed. The four cells share seed families and
cannot be pooled as independent observations. No field observer or
perceived-interference measurement accompanies this repair.

### Lower-cover normalization regression

The repaired receiver reran the same two lower-cover confirmation cells
and seeds from the 29.08 s run, taking 31.22 s on two workers. The
separately calibrated Helper counts remained 43/48 in Moderate and
42/48 in Disturbed, with zero wrong words, and both null-burst counts
were 0/24. The original counts were 1/24 and 0/24. With the active
policy, recovery remained 42/48 in both profiles, closure remained
18/24 and 19/24, and null bursts were 1/24 and 0/24. Both runs had
zero wrong DATA words and no active-policy tail or fully quiet false
admissions. Covariance correct counts changed from 9 to 8/48 in
Moderate and from 7 to 8/48 in Disturbed. This paired check addresses
a regression in the original experiment's geometry and approximately
constant reliability region.

### Final scoring with bounded bin influence

An eight-copy full-amplitude TX fixture exposed one wrong quiet admission
when a bright tone straddled a searched aperture boundary. The final
receiver caps each normalized bin's contribution at 16 times the
estimated local noise power and retains its measured phase. The native
FFT readout uses the measured, uncapped power. This cap bounds the
influence of one bright bin while retaining the count and schedule of
all candidate tones.

The four-cell confirmation reran with the same seeds and clipping
reference so any differences come from scored evidence. Its 28.50 s
four-worker results retained the correct, wrong, absent, beacon-only
and fully quiet counts listed above. The aligned eight-copy Moderate
case closed 10/12 records, up from 9/12, with the one previous tail
admission removed. The unavailable-pilot control also lost its one
tail admission. The two-copy high-cover and clean controls each still
had one tail admission in 24 scored tail words.

The separate Disturbed control uses 1 Hz diffuse width and 2 ms
physical and declared excess delay, eight copies and the same
+10 dB/bin cover, 1 mW FSK and 100 W sampled peak reference. DATA
and no-DATA seed bases are `b17c39d258ea0f80` and
`c06b432a8d51e700`, distinct from all previous cover runs. With
the same active cutoffs it recovered and correctly closed **11/12**
records, with zero wrong words, 0/12 affected beacon-only bursts,
0/24 tail admissions and 0/48 fully quiet admissions. All 12
active words selected Helper. The pilot-pair mean ranged from
20.14 to 24.89 W and the auxiliary mean was 2.181 mW. The run
took 25.74 s using one worker.

The capped receiver also reran the two lower-cover confirmation cells
in 30.83 s on two workers. All printed recovery, closure and null
counts and score cutoffs matched the preceding normalization regression.
