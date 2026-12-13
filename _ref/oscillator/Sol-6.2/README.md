# Oscillator slew for received-signal history searches

Research review, 12 December 2026. Matrix Modem is the reference application.
The literature covers quartz sensitivity, oscillator circuits, clock
disciplining and environmental loads in considerable depth. Published
coverage of **short-window frequency slew across units of the named devices
in representative installations** is much thinner. The strongest evidence
is often a chamber experiment, a few commercial units, a static product
specification or a single enthusiast's time trace. These answer different
parts of the default-setting question.

| Decision | Finding |
| --- | --- |
| How to use ±200 ppm | Treat it as an absolute offset magnitude for the oscillator or pair explicitly named. Two independent ±200 ppm endpoints allow ±400 ppm differential offset. Choose the motion allowance separately. |
| Whether to change Matrix Auto | Keep Indoor HVAC as an existing **engineering search setting** for in-scope, continuous operation. The reviewed evidence supports neither a numerical replacement across these classes nor a field coverage claim for the existing settings. Rapid thermal presets remain useful stress cases. |
| Where the present settings have the weakest basis | The CB/ATS Mini class uses offset and analogue evidence. The IC-7100 has one useful receive-frequency trace and a quasi-static manufacturer specification at 430 MHz. The three locked GPSDO settings assume a demanding pairwise offset envelope before their rate assumptions even apply. |
| What a hard historical bound requires | Specify the observable, oscillator topology, measurement bandwidth, interval, product and operating domain. Allow wider hypotheses or reacquisition for credible out-of-model motion, subject to sampled passband, latency and work. |
| What to measure first | Collect synchronized RF/audio phase and temperature across startup, TX duty and fan events on the named radios, and log both reference outputs and GPSDO operating state across lock transitions. Keep common HF path Doppler separate with a bench reference. |

## Reading the evidence

- [Physics and environmental conditions](physics-and-environments.md) covers
  equilibrium sensitivity, gradients, hysteresis, hysteresis versus ramp
  rate, convection, radiative heating, humidity and nonthermal effects.
- [Device and output evidence](hardware-evidence.md) compares PC system
  clocks, consumer audio timing, CB SSB, ATS Mini V4, IC-7100, and locked and
  unlocked GPSDOs. It gives published secants and limits on their transfer.
- [Matrix search bounds and implementation candidates](matrix-history.md)
  maps those observations into RF, audio timing, long-word carrier search,
  and comparison of received history.
- [Measurement and replay plan](../../../_appraisal/oscillator/Sol-6.2/measurement-plan.md)
  describes an instrumented pilot and subsequent coverage.
- [Reproducible geometry calculations](../../../_appraisal/oscillator/Sol-6.2/geometry-check.md)
  reproduce the current preset arithmetic and show the consequences of
  observation interval and trajectory shape.
- [Public PPS counter trace check](../../../_appraisal/oscillator/Sol-6.2/pps-counter-check.md)
  quantifies gate-dependent apparent slew and suspect readings for one
  Arduino Due installation.

## Literature coverage and evidence criteria

This is a targeted, cross-disciplinary literature review. Searches covered
vacuum and packaged quartz temperature dynamics, time and frequency
metrology, measurement of PC and audio clocks, transceiver servicing and
community bench tests, GNSS disciplining and holdover, and field thermal
exposure. The review follows references between modern reviews and earlier
primary experiments and includes recent work through 2026 where identified.
Source links point to the original study, specification or named test
where available. Where access was limited to the abstract or public
figures, the review uses only what those materials establish. Published
graphs supply approximate coordinates or the authors' stated values.

Evidence is identified by what was observed. Direct output measurements
can establish that an event occurred on the tested unit, and sometimes
give a rate over the stated interval. Controlled mechanism experiments
establish responses in their own package and test conditions. An analogue
can suggest a test for a different device. Specifications define declared
conditions. Engineering estimates and theoretical bounds expose assumptions
for design. None of these by themselves estimates the fraction of deployed
modems with a given excursion rate. The field coverage gaps are especially
large for cheap SSB radios and hobbyist XO-based GPSDOs.

The review distinguishes electrode or resonator temperature, board and
enclosure conditions, output frequency, and the frequency estimated by
the receiver. Measurements from the same instrument, unit, day, or thermal
transition remain dependent. Unknown sample counts, unreported counter
gates and uncertain synchronization limit quantitative comparisons.

Related project evidence includes the prior
[Matrix oscillator allowances and trajectory rationale](../../algorithms-matrixModem/fsk-long-duration.md#oscillator-environment-estimates),
[received-history correlation experiment](../../algorithms-matrixModem/Sol-6.2/received-history-drift.md),
and [shared oscillator assumptions](../../../docs/oscillator-models.md).
The application replays in the Matrix guide qualify scoped synthetic
captures. This literature review includes theoretical checks and an experiment
design. The limited public trace reanalysis uses existing measurements
from one auxiliary device and does not characterize the named modems
or radio installations.
