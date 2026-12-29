# Satellite frequency stability and Matrix FSK acquisition

Evidence reviewed 28 December 2026 UTC. Covers all 12 modes in the
[Matrix satellite catalog](../../../src/satellite/catalog.cpp), including
both AO-7 transponders and the receive-only reference. This updates the
[earlier frequency review](../Fable-5.2/30-satellites-and-transponders.md#the-translation-oscillator-is-a-frequency-error-outside-any-orbit-model),
especially the earlier gaps for JO-97 and TO-108. The figures below describe
particular measurements and reports. They do not set software defaults,
guaranteed search limits or present operating permissions.

**A large offset can be quite repeatable. A small offset can change abruptly.**
The first matters when choosing where to listen. The second matters while
accumulating a weak message. Several sources describe a ground station's
tuning setting, which includes its own frequency and tracking errors.
No catalog-wide evidence establishes an aging rate, a maximum jump or a
probability of remaining locked for a whole pass.

## What can move

| Mode | Across passes or years | During a pass or tone |
|---|---|---|
| [JO-97 U/v](#jo-97) | Operator settings near −1.8 to −2.0 kHz. Two returns at KD5OH near −1.7 kHz. | The returns differed by 43 Hz. Eclipse-associated jumps have also been reported. |
| [RS-44 V/u](#rs-44) | Older −450 Hz setting. Recent reports and measurements cluster around −1.9 to −2.65 kHz. | Two local beacon readings differed by 4 Hz in 216 s. Other passes showed hundreds of hertz of residual movement. |
| [TO-108 U/v](#to-108) | One +800 Hz operator setting. Repeatability unknown. | Intermittent relay. Frequency continuity on restart unknown. |
| [AO-73 U/v](#ao-73) | A cold **uplink passband** can move up by 15 kHz. | Several kHz of apparent uplink motion reported. Beacon drift and steps measured separately. |
| [AO-7 A](#ao-7) | No reliable offset series for the 29 MHz return. | Power loss and mode changes possible. Mode A drift remains unquantified. |
| [AO-7 B](#ao-7) | One historical tracking file implies a +1.7 kHz translation correction. | Load-dependent chirp, potentially absent from a separate beacon. |
| [FO-29 V/u](#fo-29) | Return corrections near +2.1 to +2.4 kHz and an earlier +4.2 kHz observation. | One return drifted at about 0.111 Hz/s. SSB/CW restriction applies. |
| [QO-100 NB](#qo-100) | Early +144 Hz beacon observation. Thermal excursions around 10 Hz in a later study. | Very good short-term stability. Slow motion over minutes remains measurable. |
| [SO-50 FM](#so-50) | Several lower downlink centers reported relative to 436.795 MHz. | Historical abrupt shifts of 3–5 kHz, occasionally 5–10 kHz. |
| [ISS FM](#iss) | Radio specification available. No measured long-term offset series here. | No demonstrated bound on short-term residuals in repeater operation. |
| [SO-131 / UNNE-1B FM](#so-131) | Long-term carrier offset unknown. | Opposite sweeps on different held tones, up to 328 Hz over 128 ms in the examples. |
| [LASARsat CW](#lasarsat) | A local +290 Hz setting worked on two passes. | Station assumptions changed the fit on identical audio. No independent drift bound. |

### Reading the numbers

For a Doppler-corrected return, positive means the received signal was
higher than the prediction. For a reported dial setting, the sign and
frequency leg follow the source. RIT means the operator shifted **receive**
tuning. Treat a tracking-file adjustment, a beacon residual, a measured
relay return and a shift of the spacecraft's input filter as separate
observations. On an inverting relay, increasing the actual uplink frequency
lowers the translated frequency if the translator stays fixed.

For a known waveform, compare received RF with the predicted RF **for the
tone actually sent** at the observation time. Account for both Doppler legs,
sideband, audio frequency, scheduled dial changes and any correction already
applied. With an unknown transmitter, its chosen frequency and tracking
strategy may dominate the residual. A steady terrestrial carrier can even
appear to sweep after subtracting predicted satellite Doppler.

## Linear transponders

### JO-97

* [7L1ETP's 2021–22 IC-9700 settings][etp] give −1.80 kHz. [JA1CPA's IC-9700
  loop tests][cpa] found a usable SSB return with −2.0 kHz RIT on both
  10 and 23 August 2025. The 11 August entry questions whether the setting
  varied during the pass. It gives no calibrated drift trace.
* [AMSAT, 9 May 2021](https://www.amsat.org/ans-129-amsat-news-service-weekly-bulletins-for-may-9-2021/)
  records W2RTV observing jumps during an apparent eclipse reboot. Neither
  the cause, jump size nor recurrence rate was established. Telemetry had
  ceased while the relay could still operate.
* [28 December field log and audio][field] give −1,711 and −1,668 Hz
  after orbital compensation for two 61.44 s Matrix transmissions from
  Cedar Park to KD5OH. Their openings were 124.928 s apart. These are
  two fits in one pass, with different recording streams at the same site.
  The first ranked the correct word before the recording ended. The second
  completed offline after recentering, interference treatment and timing
  refinement. A hypothetical −1,800 Hz receive center leaves +89 and
  +132 Hz, both inside that replay's ±435 Hz search. The 43 Hz difference
  cannot establish a continuous slope or rule out a jump between bursts.

The independent settings support trying a displaced receive center. They
cannot isolate the spacecraft oscillator. Near culmination, rapid changes
in predicted Doppler and delayed dial commands are additional sources of
error. See the [uplink and timing analysis](jo97-uplink.md) and
[interference controls](measurements/cedar-park-matrix-20261228/interference.md).
The fixed 145.870365 MHz stripe at KD5OH is unsuitable for estimating the
satellite correction.

### RS-44

[7L1ETP][etp] listed −0.45 kHz. [JA1CPA][cpa] reported about −1.9 kHz
in August 2025 and questioned larger excursions on other passes.
[SkyRoof](https://ve3nea.github.io/SkyRoof/users_guide/frequency_scale.html)
illustrates −1.9 kHz for **beacon alignment**. An [FT4 operator][ft4]
reported about −2 kHz with day-to-day variation. The [Cedar Park comparison](frequency-acquisition.md#evidence-by-observable)
includes −2,603 and −2,607 Hz on one pass and −2,652 to −2,647 Hz on
another. It also records an inferred −2,642 Hz FT4 return. These different
methods and stations cannot justify extrapolating a secular drift rate.

* The [2020 AMSAT Journal experiment, figure 1](https://edge.flexradio.com/www/uploads/20200818232601/The-AMSAT-Journal-May-June-2020-FT4.pdf#page=2)
  saw corrected CW beacon deviations from closest approach of about 350 Hz
  on an 85° pass and 200 Hz on a 9° pass. These include tracking error.
* On [26 December](measurements/rs44-matrix-20261226/README.md), after
  the same −2,600 Hz baseline, the New Mexico residuals were +398, +406,
  +410 and +402 Hz. New York measured +1,621, +1,609 and +1,586 Hz on
  words 2–4. A common transmitter or satellite shift alone cannot explain
  the roughly 1.2 kHz disagreement on the same words. Keep the receiver,
  its reference, timing and path attached to every correction.

### TO-108

[7L1ETP][etp] lists +0.80 kHz. That is a candidate setting outside a
zero-centered ±435 Hz search. No second calibrated return establishes
its persistence. [AMSAT](https://www.amsat.org/two-way-satellites/to-108/)
reports approximately 2 s on and 5 s off. The gate describes availability.
Frequency, phase and even the duration of the next opening remain uncertain.
Do not infer oscillator drift from the gaps or transfer an offset from the
145.910 or 145.890 MHz channels without comparing them to a relay return.

The [27 December attempt](measurements/to108-matrix-20261227/README.md)
and [28 December attempts][field] yielded no confirmed word. The apparent
stripe at KD5OH persisted outside the transmissions. Neither a displaced
relay nor an inactive one was identified by those negative results.

### AO-73

The [FUNcube team](https://funcube.org.uk/overview/) gives a cold-positive
uplink excursion up to 15 kHz. [AMSAT-UK](https://amsat-uk.org/2023/12/13/ao-73-back-in-transponder-mode/)
locates the thermal problem in the 70 cm receiver. With a 20 kHz input
passband, a nominal uplink can miss the receiver entirely. Widening the
ground receive search cannot restore energy lost there.

* [K8YSE's early observations](https://funcube.org.uk/working-documents/latest-two-line-elements/)
  report +8 to +12 kHz uplink corrections and 4 to 4.7 kHz motion across
  individual passes. The observer also questioned the orbital elements.
  [7L1ETP][etp] used +4.5 and +1.5 kHz on northbound and southbound passes.
  [JA1CPA][cpa] reported +8.1 kHz **RIT** on 11 August 2025. These are
  different adjustments. Direction alone cannot predict the temperature.
* The [historical measurement review](../Fable-5.2/reviews/review-orbit-refinement-from-measurements.md#53-separating-oscillator-behaviour-from-orbital-doppler)
  records telemetry moving about 600 Hz down in sunlight and 800 Hz up
  in eclipse on two 2013 passes, and reports of 1–1.5 kHz steps. A beacon
  track alone cannot establish the concurrent uplink passband position.
* The [28 December 2026 recordings](measurements/ao73-matrix-20261228/README.md)
  put the New York return at +1.93 and +2.45 kHz relative to the predicted
  145.958 MHz downlink on a fixed nominal 435.142 MHz uplink in eclipse.
  The separate Morse identifiers corroborated the change. In 114 seconds
  it exceeded this profile's ±435 Hz fine search. Reacquire the relay
  center during a pass. Two samples cannot distinguish a step from drift
  or establish a correction for a different receiver.

### AO-7

The two modes share an orbit and power supply. Keep separate frequency
histories. [2M0SQL's SatPC32 file](https://gist.github.com/magicbug/a0eaa67b8afa188d400bc482f7fe90f4)
uses the nominal pair for **A** and 432.1517 / 145.950 MHz for **B**.
The latter sum is 1.7 kHz above nominal. Neither entry measures stability.

For **B**, the [2024 spacecraft engineering report, pp. 34–35](https://www.amsat.org/wordpress/wp-content/uploads/2024/10/AO-7-History-Lesson-Complete_241015.pdf#page=35)
links short chirps to supply variations under keyed load. The separate
435.1 MHz beacon lacked that chirp in those observations. An [FT4 operator][ft4]
also describes audible warble. No calibrated Hz-per-watt relation or
equivalent Mode A measurement was established. A loss of sunlight or
mode change can interrupt reception altogether. See the [power history](health-ao7-fo29.md).

### FO-29

[7L1ETP][etp] listed +2.40 kHz. [JA1CPA][cpa] estimated the return
setting moved from about +2.3 to +2.1 kHz over ten minutes on 10 August
2025. In [Estévez's 2017 eclipse recording](https://destevez.net/2017/11/first-ft8-test-through-fo-29/),
the transponded signal was about +4.2 kHz and the CW beacon +3.6 kHz.
The estimated slope magnitudes were 0.111 and 0.085 Hz/s respectively.
The first would accumulate about 67 Hz in ten minutes if sustained.
The beacon and relay differ even on the same pass. Preserve this as
historical receive evidence. [Published restrictions](https://www.amsat.org/ans-081-amsat-news-service-bulletins/)
limit use to SSB and CW.

### QO-100

[March 2019 GPS-referenced measurements](https://destevez.net/2019/03/measuring-qo-100-beacons-frequency/)
placed the NB beacons about 144 Hz high relative to their then-published
frequencies. [Later measurements](https://destevez.net/2019/11/more-frequency-measurements-of-the-qo-100-nb-transponder/)
bounded short-term fractional oscillator instability below 10⁻¹¹ at the
measurement limit. A [2020 thermal study](https://www.pabr.org/radio/qo100lo/qo100lo.en.pdf#page=4)
reports excursions around 10 Hz and apparent heating episodes of about
5 Hz in 15–20 minutes. Absolute offset, short-term stability and thermal
excursion answer different questions. Keep the ground LNB, upconverter,
their references and the daily Doppler component separate.

## Single-channel repeaters and receive-only reference

### SO-50

[AMSAT](https://www.amsat.org/two-way-satellites/so-50-satellite-information/)
lists 436.795 MHz. [SatNOGS](https://db.satnogs.org/satellite/27607/)
records 436.793 MHz (−2 kHz). In [June 2014](https://mail.amsat.org/archives/pipermail/amsat-bb/2014-June/049513.html)
OZ1MY used 436.791 and 436.788 MHz as alternate centers. In
[September 2014](https://mail.amsat.org/archives/pipermail/amsat-bb/2014-September/050715.html)
operators described abrupt 3–5 kHz shifts and occasional 5–10 kHz shifts.
The historical jumps can exceed an entire SSB filter. Their present
recurrence and cause are unknown. A list of Doppler tuning steps alone
does not show a jump. The [local survey](so50-vertical-coverage.md)
did not calibrate these offsets.

### ISS

[ARISS](https://www.ariss.org/current-status-of-iss-stations.html)
identifies the Columbus voice repeater as a D710GA with a 437.800 MHz
downlink. The [commercial Kenwood manual](https://kasc.kenwood.com/files/prod/2681/5/TM-D710GE_GA_Instruction_Manual_B62-2562-00.pdf#page=53)
specifies ±5 ppm from −10 to +50 °C, equivalent to ±2,189 Hz at that
frequency. This is an equipment comparison only. The flight unit's
actual bias, aging and behavior during keying remain unmeasured here.
Keep voice repeater, packet and other station hardware observations separate.

### SO-131

[AMSAT-EA](https://www.amsat-ea.org/app/download/14192756/AMSAT%2BEA%2B-%2BTransmissions%2Boverview%2Bfor%2BUNNE-1B.pdf)
describes different relay modes. No long-term oscillator series was found
for the tested path. In the [28 December Arkansas recording](measurements/cedar-park-matrix-20261228/SO-131-chirps.md),
two selected held tones moved +164 and −328 Hz in 128 ms. Predicted
orbital motion before compensation was only about 9 Hz over that interval.
Of 28 selected tones, 19 moved at least one 62.5 Hz spacing over the
central 96 ms. Median absolute movement was 82 Hz. Across 20 adjacent
pairs the jumps correlated 0.996 with the sent changes.

The direction depended on the tone. Test signal-dependent distortion
separately from common oscillator wander. A fitted relaxation time near
0.5 s describes one subset. A wrong word also correlated 0.983 on only
five pairs in a control. Neither the fit nor the apparent center is a
universal correction. Ordinary native replay missed the word.

On [29 December with transmit compensation](measurements/so131-matrix-20261229/README.md),
the corresponding full-band median was 11.72 Hz over 108 selected tones.
Different tone orders, fading and hardware limit the comparison. The
[early and late fits](measurements/so131-matrix-20261229/sensitivity/README.md)
gave 0.555 and 0.545 s. More commands reached the lower limit late in the
word. The held-out median frequency residual was +22.4 Hz. Neither that
residual nor the −1290 Hz receiver correction isolates spacecraft drift.

### LASARsat

The [Cedar Park CW replay](lasarsat-live-reception.md) found the identifier
with +290 Hz on two passes on 21 December. On the [second pass](lasarsat-live-reception.md#held-out-pass-0602-utc)
the public city preset needed a different fit, +306 Hz, on the same
audio. The difference illustrates site sensitivity. It supplies no
time derivative, long-term calibration or evidence for a two-way relay.

## Using and extending the evidence

* Start with the [published pairs and operating limits](operating-requirements.md)
  and the [Matrix channel choices](matrix-channels.md). Treat historical
  settings as candidate search centers. Recheck after a long absence,
  power interruption, eclipse transition or mode change. Keep unmeasured
  behavior explicitly unknown.
* Check the physical receive passband before counting digital search
  bins. An unchanged 2.2 kHz signal displaced anywhere within ±2 kHz
  requires at least 6.2 kHz of simultaneous coverage before filter guards.
  A retune loses observations. Score surviving fragments against the
  same transmission's time and tone schedule, preserving gaps. Test
  constant offset, smooth drift, sudden steps and tone-dependent sweeps
  separately before combining them in a simulation.
* Keep a receiver-specific residual separate from the orbital solution.
  Compare simultaneous receivers on the same words and compare beacon and
  relay independently. Preserve the UTC, site, orbit epoch, illumination,
  mode, commanded dials and retune times, audio reference, passband, prior
  corrections, uncertainty and negative controls with any new study.
  See [passive tuning](passive-tuning.md) and [field lessons](field-lessons.md).

[etp]: http://blog.livedoor.jp/junta_o/archives/51030746.html
[cpa]: https://ja1cpa.jimdoweb.com/衛星通信/37-アップリンク周波数とダウンリンク周波数とドップラーシフトの話/
[ft4]: https://ericaslab.dev/post/ft4_on_sats/
[field]: measurements/cedar-park-matrix-20261228/README.md
