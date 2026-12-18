# Satellite Doppler for the Matrix Modem through linear transponders: research pass (Fable-5.2)

17 December 2026 · Literature research (eleven evidence reviews), four
theoretical calculations · research only: no modem code, interface or planner
value was changed, and nothing was transmitted or received

This pass asks what it would take to use the Matrix Modem, the repository's
weak-signal M-FSK modem, through amateur-radio satellites that carry linear
(SSB) transponders, with omnidirectional antennas and an IC-7100 class radio,
as a dependable paging-like service that does not noticeably occupy the
satellite. Its centre is the Doppler shift and four ways of removing it:
prediction from the station's location and the satellite's orbit hours or days
ahead (the preferred way), the measured Doppler of the satellite's beacon, a
sparing radar-like transmission through the satellite that also updates the
prediction, and the transmissions of other users. The request, and the wider
idea behind it, are the user's entry "SSB Satellite Messaging and Paging" in
[`FURTHER-agents.txt`](../../../FURTHER-agents.txt).

The work is research and stays in this directory. It begins from the natural
phenomenon and the situations it produces, from moderate to worst case, and
only then lists possible implementations. Those are options. None has been
built or tested, and better ones may exist.

Read each figure with its evidence label. Most measured figures come from one
satellite, one pass or one unit; the ranges for orbit-prediction error are
inferred from satellites other than the ones in question; every Doppler table
is a theoretical calculation; and nothing here has been tried in a receiver or
on the air. The directory name records provenance.

## Notes

| Note | Question | Evidence |
| --- | --- | --- |
| [Doppler over a pass](10-doppler-over-a-pass.md) | How large are the shift, its rate and the rate's own change over a pass, by orbit and elevation, and what do two hops through a transponder do? | Kinematics review; theoretical [pass kinematics](calc/README.md) |
| [Orbit prediction and timing error](20-orbit-prediction-and-timing-error.md) | How wrong is a prediction from public elements, how does that grow with age and space weather, and what else looks like the same error? | Prediction-accuracy review, with the software, station and refinement reviews |
| [Satellites and transponders](30-satellites-and-transponders.md) | Which linear transponders exist in December 2026, when are they on, and what do their oscillators and beacons do? | Satellite review, with the link, refinement and practice reviews; theoretical [shared visibility](calc/README.md) |
| [Propagation, fading and noise](40-propagation-fading-and-noise.md) | What does the path do beyond orbital Doppler: scintillation, Faraday rotation, satellite rotation, ground reflection, noise? | Propagation review, with the kinematics and satellite reviews |
| [Link budget, coexistence and rules](50-link-budget-coexistence-and-rules.md) | What reaches an omnidirectional antenna, how weak must a signal be to go unnoticed, and what do operators' terms and regulations say? | Link-budget and rules review |
| [The station](60-station-radio-clock-and-control.md) | What can an IC-7100 do and not do: tuning steps, half duplex, clock, latency, a second receiver? | Station-hardware review, with the practice and software reviews |
| [Receiving under residual Doppler](65-receiving-under-residual-doppler.md) | What can a weak-signal M-FSK receiver do when the Doppler is mostly but not exactly predicted, and what does the modem search today? | Estimation review, repository-context review, refinement review; theoretical [tone loss](calc/README.md) |
| [The four routes against the evidence](70-compensation-routes-against-the-evidence.md) | What does each of the four compensation routes remove, what does it leave, and what precedent does it have? | Refinement and practice reviews in full, with all the others |
| [Situations from moderate to worst](80-situations-moderate-to-worst.md) | After both stations correct their own hop, what is left for the receiver in each situation, and what else is wrong at the same time? | All of the above; theoretical [residual budget](calc/README.md) |
| [A satellite tab](85-satellite-tab-data-and-software.md) | What would a satellite tab have to know, where can each item come from and on what terms, and what do existing trackers do? | Software and data review, with the repository's own contracts |
| [Possible implementations](90-possible-implementations.md) | What forms could an implementation take, what does each rest on, and what could go wrong? | Options only, drawn from every note |

Notes 10 to 70 and 85 were each written from the evidence reviews by a
separate writer; notes 80 and 90 and this README cut across them.

## Evidence reviews

Each review states its sources, marks what was opened, read as an abstract or
taken second-hand, labels every figure, and ends with what it could not
establish. The notes above are built from them and do not replace them.

- [Repository context: what the Matrix Modem searches and declares today](reviews/review-matrix-modem-repository-context.md)
- [Doppler kinematics of a pass and of two hops](reviews/review-doppler-kinematics.md)
- [Accuracy of public orbit predictions](reviews/review-orbit-prediction-accuracy.md)
- [Orbit refinement from measurements: beacons, sounding, other users](reviews/review-orbit-refinement-from-measurements.md)
- [Doppler compensation in practice](reviews/review-doppler-compensation-practice.md)
- [Doppler estimation and signal processing](reviews/review-doppler-estimation-signal-processing.md)
- [Linear-transponder satellites, December 2026](reviews/review-linear-transponder-satellites.md)
- [Link budget and operating rules](reviews/review-link-budget-and-operating-rules.md)
- [Propagation, fading and scintillation](reviews/review-propagation-fading-scintillation.md)
- [The IC-7100 and station hardware](reviews/review-ic7100-and-station-hardware.md)
- [Software and data sources](reviews/review-software-and-data-sources.md)

The [research brief](reviews/research-brief.md) and
[synthesis brief](reviews/synthesis-brief.md) record what the reviewers and
writers were asked. Each review's arithmetic is reproduced by a script with
its output in [`reviews/scripts/`](reviews/scripts/).

## Theoretical calculations

Four standard-library programs with their outputs are in [`calc/`](calc/README.md):
pass kinematics, tone loss under residual Doppler, shared visibility of two
stations, and a term-by-term residual budget by situation. They are
theoretical, state their assumptions, use round-number example orbits and not
the elements of any real satellite, and are research material under the
repository's
[theoretical-calculation rule](../../../docs/development.md#theoretical-calculations).

## Findings

Each finding carries its label and the note that holds the detail.
"Modelled" means one of the theoretical calculations here.

### The motion

1. **One hop shifts a carrier by ±20 to ±24 ppm**: ±2.9 to ±3.5 kHz at
   145.9 MHz and ±8.6 to ±10.4 kHz at 435.1 MHz for orbits of 400 to 1,450 km.
   The rate is largest at closest approach, 43 to 185 Hz/s at 435.1 MHz on an
   overhead pass, and itself changes by 0.17 to 2.85 Hz/s² `[modelled]`
   ([note 10](10-doppler-over-a-pass.md)). A low-perigee elliptical orbit of
   the kind imagined for simple future satellites reaches 421 Hz/s and
   12.3 Hz/s² at an overhead perigee `[modelled]`.
2. **Through an inverting transponder a station's own returned signal behaves
   like a carrier at the difference of the two bands; a link between separated
   stations cancels less.** For a 145.9/435.1 MHz pair the net shift between
   two stations is bounded by ±11.5 to ±13.8 kHz and can slew at the higher
   band's full rate `[modelled]`, `[derived]`. The whole signal is also
   stretched in time, by up to ±24 ppm per hop
   ([note 10](10-doppler-over-a-pass.md)).
3. **Uncorrected, the motion is 25 to 106 times what the modem plans for.** A
   5.12 s word moves up to 814 Hz at 435 MHz on a 500 km pass and a 160 ms
   tone loses 4.2 dB to the sweep alone `[modelled]`; the application's drift
   allowance for an IC-7100 pair is about 1.7 Hz/s there `[derived]`
   ([note 65](65-receiving-under-residual-doppler.md)).
4. **A prediction whose timing is wrong by δt leaves an offset of (rate × δt)
   and a drift of (second derivative × δt)**: 16 Hz and 0.2 Hz/s per 0.1 s on
   a 500 km overhead pass at 435 MHz, 5.3 Hz and 0.025 Hz/s on an RS-44-like
   pass `[modelled]` ([note 10](10-doppler-over-a-pass.md)).

### Prediction (route 1)

5. **The error of public orbital elements is almost entirely along the track,
   so it is one timing error per pass** `[measured]` (several studies, none
   of an amateur transponder satellite). The reviews' planning ranges are 0.15
   to 0.35 s at one day and 0.8 to 1.6 s at one week above 700 km; 0.25 to
   0.65 s and 2 to 5 s at 450 to 600 km; 1.3 to 3.9 s after one day below
   400 km `[review inference]`
   ([note 20](20-orbit-prediction-and-timing-error.md)).
6. **A prediction made hours ahead bounds the timing error to the ranges of
   finding 5, not to a tone spacing; days ahead is workable above 700 km,
   uncertain at 450 to 600 km and limited to about a day below 400 km**
   `[review inference]`, from ranges that are themselves inferred from few
   satellites. A geomagnetic storm can add about 1.3 s in one day and 5 s in
   two `[derived]` from one satellite's measured decay (its altitude was not
   captured; 510 km is assumed), and the forecast of the May 2024 storm's
   onset failed `[measured]`
   ([note 20](20-orbit-prediction-and-timing-error.md)).
7. **Established satellites have fresh elements; new ones do not.** In one
   snapshot the 97 amateur objects' elements were 3.2 to 62 hours old, median
   11.5 `[measured]`; elements for five recent shared launches appeared 9 to
   29 days late `[measured]`. Five-digit catalogue numbers ran out on 11 July
   2026, and three amateur objects can no longer be written in the classic
   two-line format `[documentation]`, `[measured]`
   ([note 20](20-orbit-prediction-and-timing-error.md);
   [note 85](85-satellite-tab-data-and-software.md)).
8. **The station's own errors are as large as the orbit's.** A six-character
   locator is worth 0.46 to 0.73 s, a spherical-Earth station position 82 to
   324 Hz at 435 MHz, and a free-running computer clock about 0.9 s per day
   at an assumed 10 ppm (no clock was measured) `[derived]`; audio and command latency of the radio has not been measured
   by anyone ([note 20](20-orbit-prediction-and-timing-error.md);
   [note 60](60-station-radio-clock-and-control.md)).

### What no orbit model contains

9. **The satellite's translation oscillator moves every signal in the passband
   together, by hundreds of hertz to kilohertz where it has been measured**:
   144 Hz on QO-100 `[measured]` (one station), about 4.2 kHz on FO-29
   `[measured]` (one pass), up to 15 kHz with temperature on AO-73
   `[documentation]`. **For RS-44, the one continuously available low-orbit
   transponder, no measurement was found**
   ([note 30](30-satellites-and-transponders.md)).
10. **Two radios at their ±0.5 ppm specification add up to 291 Hz across the
    two bands** `[derived]`; the IC-7100's service tolerance of ±30 Hz at
    440 MHz would make that about 40 Hz `[documentation]`, `[derived]`
    ([note 60](60-station-radio-clock-and-control.md)).
11. **After both stations correct their own hop, the residual has three parts
    that behave differently.** A constant part is 66 Hz when satellite and
    radios have been calibrated and kilohertz when they have not; a part that
    follows the Doppler-rate curve is 13 to 114 Hz with elements under a day
    old and up to kilohertz with week-old elements on a low satellite; and a
    drift of 1.3 to 3.8 Hz/s in the moderate cases comes mostly from the
    radios and the transponder, not the orbit `[modelled]`, with several
    inputs assumed ([note 80](80-situations-moderate-to-worst.md)).

### The four routes

12. **Prediction removes the orbital Doppler to within one timing error and
    nothing else.** Existing amateur practice and the professional precedent
    (satellite NB-IoT) both pre-correct each station's own hop `[documentation]`,
    `[standard]`. The professional precedent does so with ephemeris seconds
    to 15 minutes old and a budget of ±0.1 to 0.2 ppm, and leaves the
    transponder's own error to the network; it is not a precedent for day-old
    elements ([note 70](70-compensation-routes-against-the-evidence.md)).
13. **A beacon gives the timing error, not the constant.** A whole pass of
    beacon Doppler bounds the timing error well below 0.1 s in the
    random-error sense `[derived]`, and one-number corrections of 2 to 7 s
    have been made from Doppler with amateur equipment `[measured]` (one
    CubeSat). The bound is a calculation: published amateur fits leave 15 to
    220 Hz RMS `[operator report]`, and no published example reaches ±0.1 s
    from an amateur beacon with a stated reference. It costs the satellite
    nothing. It does not show the translation
    error unless beacon and transponder share an oscillator, which is
    established for no low-orbit satellite. RS-44 is the only low-orbit
    transponder that is on all the time and has a working beacon; AO-73's
    beacon is continuous but its transponder runs only in eclipse
    ([note 70](70-compensation-routes-against-the-evidence.md)).
14. **Only a signal that has been through the transponder shows the
    translation error.** Sounding with the station's own signal is the
    documented way operators calibrate, by ear `[documentation]`. No precedent
    was found for a user sounding a low-orbit amateur transponder with a weak
    probe, or for ranging one; it needs a second receiver, since an IC-7100
    cannot hear its own echo ([note 70](70-compensation-routes-against-the-evidence.md);
    [note 60](60-station-radio-clock-and-control.md)).
15. **Updating the prediction for others has a working model elsewhere.** The
    laser-ranging community has shared a one-number time bias per satellite
    since the 1990s `[documentation]`. Among amateurs it exists as a proposal
    only `[operator report]`. A bias measured at one station contains that
    station's clock and position errors, and a translation offset its
    reference error ([note 70](70-compensation-routes-against-the-evidence.md)).
16. **Other users' signals are unsupported as a reference.** Each has an
    unknown offset and tuning history; about half kept a fixed frequency at
    the satellite in one 2010 survey `[operator report]`. No demonstration on
    a linear transponder was found
    ([note 70](70-compensation-routes-against-the-evidence.md)).

### The station

17. **An IC-7100 can send a word or receive one, and cannot hear its own
    signal through a low-orbit transponder**, except marginally at the horizon
    of the highest satellites: its receiver recovers in about 30 ms
    `[measured]` (one unit, on one band; the cross-band figure was not found)
    and the echo ends 3 to 31 ms after the transmission `[derived]`. It
    therefore cannot monitor its own downlink, which the IARU Region 1
    handbook encourages for every linear transponder `[standard]`. Its synthesiser has no loop to settle. Whether a
    frequency step keeps phase, mutes the receiver or disturbs the transmitted
    signal is unmeasured, and that decides whether stepping inside a tone
    costs 0.6 dB or less or 3 to 23 dB `[modelled]`
    ([note 60](60-station-radio-clock-and-control.md)).
18. **Tracking programs step the radio one to ten times a second;
    professional systems keep phase continuous or freeze the correction inside
    a transmission** `[documentation]`, `[standard]`. Holding the radio still
    for a word and correcting smoothly in the audio matches the professional
    norm, within the limit of how far the signal moves in a word
    ([note 60](60-station-radio-clock-and-control.md)).

### The path

19. **Quiet mid-latitude paths are benign; disturbed ones are not, and all the
    low-orbit data are old.** The worst measured case is 40 to 45 dB of
    peak-to-peak fading with 50 to 80 ms fades on one low poleward pass in a
    1972 storm; equatorial evening Doppler spreads reach 4.9 to 7.5 Hz
    (one-sigma, 95th to 99th percentile) near 138 MHz and 1.6 to 2.1 Hz near
    413 MHz `[measured]` (one satellite, one site, eleven near-midnight
    passes at solar maximum chosen by their author as the most severe). Every quantitative low-orbit data set found dates
    from 1971 to 1989 or 2005 to 2006
    ([note 40](40-propagation-fading-and-noise.md)).
20. **Slower fading comes from the satellite and the ground.** Rotation nulls
    recur every 1 to 8 s on the fast-spinning satellites, about the length of
    a word `[derived]`; RS-44 gives "short, deep fades" with no published
    period `[documentation]`; Faraday rotation gives several polarisation
    nulls per pass at 2 m with linear antennas `[derived]`; ground reflection
    gives fades of tens of seconds at low elevation `[derived]`. Man-made
    noise at 2 m ranges from about 4 to 17.5 dB above thermal between sites
    `[measured]` ([note 40](40-propagation-fading-and-noise.md)).

### The link, other users and rules

21. **"Not noticeable" and "receivable on an omnidirectional antenna" pull
    against each other.** A signal 15 dB below the transponder's noise
    pedestal, about the limit of audibility, reaches an omni station at −3 to
    16 dB-Hz; one at the pedestal's level, visible as a thin line and 20 dB
    below an ordinary user, at 12 to 31 dB-Hz `[derived]`. Those figures
    depend only on how well the omni station hears the pedestal, taken as 0
    to 22 dB below its own noise and measured for no low-orbit transponder.
    The modem's reference profile is put provisionally at about 17.4 dB-Hz
    for one copy `[derived]`, from an uncalibrated planner model, before
    losses and before the planner's reserve of 3 to 10 dB. A strong user
    takes more away: the review's worked example loses 16 dB beside a 1 kW
    EIRP station, in full for an omni receiver `[derived]`; the one
    measurement, 3.45 dB, is from QO-100's wideband transponder `[measured]`
    ([note 50](50-link-budget-coexistence-and-rules.md)).
22. **Milliwatts reach the pedestal**: 3 to 150 mW EIRP on a 2 m uplink and 17
    to 670 mW on a 70 cm uplink, for assumed satellite receivers `[derived]`.
    The review puts ±6 dB on these, more on a 2 m uplink, and one cross-check
    against operators' reports suggests the model is optimistic by 2 to
    13 dB `[review inference]`. The IC-7100's minimum is 2 W ([note 50](50-link-budget-coexistence-and-rules.md)).
23. **No digital contact through a linear transponder with omnidirectional
    antennas at both ends was found.** Existing practice is FT4 at under a
    watt with steerable antennas on RS-44 `[operator report]`
    ([note 50](50-link-budget-coexistence-and-rules.md)).
24. **Operators' terms and regulations constrain the service, not the
    waveform.** FO-29's licence excludes data modes and QO-100's guidelines
    exclude unattended stations outside emergencies `[documentation]`. In the
    United States the rule that authorises automatically controlled digital
    stations does not apply to an Earth station, one-way transmissions are
    limited to listed categories, and messages encoded to obscure meaning are
    prohibited `[standard]`; the modem always applies encryption, with a
    published built-in key or a private keyfile `[documentation]` (the
    link-budget review's regulatory paragraph assumed it optional). The IARU
    Region 1 handbook encourages users of any linear transponder not to
    transmit unless they can monitor their own signal `[standard]`. AO-7's
    mode B uplink at 432.1 MHz lies outside the present satellite segment and
    United States use relies on a 1974 waiver `[documentation]`. The notes
    describe these and give no legal advice
    ([note 50](50-link-budget-coexistence-and-rules.md)).

### The satellites

25. **Six satellites carried a linear transponder reported in use in
    mid-December 2026, and only RS-44 and the geostationary QO-100 are on all
    the time with a beacon** `[operator report]` (one four-day sample).
    Twenty objects with such transponders re-entered between March 2023 and
    November 2026 and nothing planned has a launch date `[documentation]`
    ([note 30](30-satellites-and-transponders.md)).
26. **One satellite cannot page at all hours.** Two stations 1,000 km apart
    share about 4.2 to 4.6 windows a day totalling 53 to 56 minutes on an
    RS-44-like or AO-7-like orbit, and about 11 minutes a day on a 500 km
    orbit; the longest wait between windows is 10 to 13 hours `[modelled]`
    ([note 30](30-satellites-and-transponders.md)).

### Receiving

27. **The limit is the search threshold, not the estimation bound, and it
    moves slowly with the number of hypotheses**: about 0.5 dB per tenfold
    increase `[derived]`. A per-pass search of timing error and constant is
    about 5.5 × 10³ hypotheses against about 7.6 × 10⁸ per word for a blind
    search `[derived]` ([note 65](65-receiving-under-residual-doppler.md)).
28. **Timing error and constant offset are nearly one quantity on a short
    arc**: correlated at +1.0000 over one 13 s word near closest approach
    `[derived]`. They separate only over the curved parts of a pass
    ([note 65](65-receiving-under-residual-doppler.md)).
29. **Tolerance of residual drift grows as the square of tone shortening.**
    The timing error that moves a 32-tone word half a tone spacing on a 500 km
    overhead pass at 435 MHz is 0.30 s for 160 ms tones and 30 s for 16 ms
    tones; on an RS-44-like pass 2.2 s and 222 s `[modelled]`
    ([note 80](80-situations-moderate-to-worst.md)).
30. **The repository has no structure for a supplied trajectory with a small
    error.** Its drift search charges an unshaped rate limit; it has one RF
    shift, a static "Fixed Doppler" calculator, no statement on transponder
    inversion, no radio control, no orbit or position input, and no
    per-profile threshold table `[documentation]`
    ([note 65](65-receiving-under-residual-doppler.md);
    [note 85](85-satellite-tab-data-and-software.md)).

### A satellite tab and possible implementations

31. **A satellite tab needs data that go stale at very different rates**:
    elements in hours to days, a translation calibration in minutes to months,
    schedules in days, the satellite list itself in years. "Corrections to
    paste" could mean new elements, a translation offset or a time bias, each
    with a precedent. Element text contains characters outside the
    repository's received-text set, and each public source has its own terms
    for automatic fetching ([note 85](85-satellite-tab-data-and-software.md)).
32. **The evidence supports a shape, not a design**: each station removes the
    predicted Doppler of its own hop smoothly; the receiver treats what is
    left as a few unknowns per pass and searches them inside the decode; the
    constant is reduced by measurement and carried as a per-satellite
    correction; tone length and copies are chosen by configuration. A
    receive-only study of RS-44's beacon and passband would answer most of the
    open questions without burdening the satellite
    ([note 90](90-possible-implementations.md)).

## What this pass does not establish

- **Anything measured on this modem, this radio or these satellites by this
  pass.** No recording was made, nothing was transmitted, and no code was run
  against a satellite path, real or simulated.
- **RS-44's translation error, its stability, whether its beacon shares the
  transponder's oscillator, its rotation period and its fade depth.** The
  only measured field figure, 200 to 350 Hz of deviation on its corrected
  beacon over two passes, is unexplained; one second-hand operator report
  (2021, not opened) says Doppler calibration held within 10 Hz on RS-44.
- **The timing error of public elements for any amateur linear-transponder
  satellite.** Every range is inferred from other satellites.
- **How an IC-7100 behaves at a frequency step, its audio and command latency,
  and its reference offset and drift at 145 and 435 MHz** beyond one figure
  on file.
- **Thresholds and margins.** The repository has no per-profile C/N0 table and
  the link model's absolute level is uncertain by more than 10 dB.
- **Present-day propagation statistics.** No low-orbit VHF or UHF
  scintillation measurement from the current solar cycle was found.
- **That any implementation option works**, how the options rank, or what
  they cost in computation.
- **Permission.** Whether a paging-like service through any of these
  satellites is allowed where the user operates, or acceptable to the
  satellites' operators, is not decided here.
- **Completeness of the literature search.** The session's shared web-search
  allowance ran out while the reviews were being written. Each review lists
  the searches it could not run and the sources it could not open; a source
  not found here is not evidence that none exists. Many pages were read
  through a summarising fetch tool, and several papers as abstracts only.
- **Probabilities.** The situations are cases, not a distribution.

## How the pass was done

- Eleven research agents each reviewed one area and wrote a review with
  evidence labels, its own arithmetic script, and a list of what it could not
  establish. One of the eleven read only the repository.
- Nine writers then each wrote one topic note from the reviews, tracing every
  figure to a review section, and reported the contradictions they found
  between reviews. The two cross-cutting notes and this README were written
  last by the coordinator.
- The theoretical calculations were written and run before the notes, so that
  writers could check review figures against an independent computation. That
  check worked in both directions: three writers found that the calculation
  README quoted an RS-44-like column that did not match its own output, and
  the README was corrected.
- Every DOI and arXiv identifier cited was checked against Crossref, the DOI
  handle service or arXiv by
  [`verify_identifiers.py`](reviews/scripts/verify_identifiers.py); the
  [output](reviews/scripts/verify_identifiers.out.txt) lists each registered
  title beside the files that cite it. On the final run 81 distinct
  identifiers were found: 56 resolved in Crossref and 25 on arXiv. The run
  also lists one item as not found, `10.3389/fspas.2023.1091340/full`; that is
  the path of a publisher's web address caught by the pattern, and the DOI
  itself, without the suffix, is among the 56. Existence of an identifier
  does not prove a citation describes the paper correctly, and most sources
  in this pass are web pages, manuals and standards with no such identifier.
- Three independent readers then compared the notes with the reviews and the
  calculation outputs for dropped caveats, changed numbers, upgraded evidence
  labels and contradictions. They reported 61 findings (13, 15 and 33). Each
  was checked against the review lines it cited, and the corrections were
  applied: one stale figure, one arithmetic slip, and otherwise conditions,
  caveats and labels that the notes had dropped or strengthened. One finding
  changed a calculation: the residual budget's RS-44-like and AO-7-like
  "moderate" rows had used the middle of the planning range where the others
  used its upper end, and were re-run on the upper end
  ([calculation README](calc/README.md)). The readers compared notes with
  reviews and outputs only; none opened a primary source, so an error made in
  a review and copied faithfully would not have been caught.
- Nothing outside `_ref/satellite/Fable-5.2/` was edited.

## Open questions

Ordered by how cheaply each could be answered. The first three groups need no
transmission through a satellite.

1. **On the bench:** what an IC-7100 does at a frequency step in receive and
   in transmit, whether it accepts frequency changes while transmitting, its
   audio and command latency, and its reference offset and drift at 145 and
   435 MHz at minimum power.
2. **Receive-only, on RS-44:** the timing error of public elements on the day
   of use; the beacon's stability and the cause of its 200 to 350 Hz
   deviation; the pedestal's level at an omnidirectional antenna relative to
   the receiver's own noise; the rotation period and fade depth; how busy the
   passband is.
3. **By replay in the native stack:** whether the existing drift search holds
   up when the signal also fades every few seconds; what a per-pass search of
   timing error and constant costs; what threshold each profile needs for a
   ten-bit word; what short tones with more copies cost against long tones
   with a drift search.
4. **With a second receiver, attended and at low level:** RS-44's translation
   error through a pass and an eclipse, and whether it tracks the beacon; how
   much uplink power sits at the pedestal; whether a probe below the pedestal
   goes unnoticed.
5. **Beyond one station:** whether a timing error measured on one pass holds
   for the next, and for how long at each height; whether a time bias and a
   translation offset can be shared without spreading one station's clock and
   reference errors; where a narrow data channel should sit in a low-orbit
   passband, and who agrees it; what the satellites' operators and the
   station's regulator permit.
