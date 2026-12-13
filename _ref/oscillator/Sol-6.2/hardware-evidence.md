# Device evidence and transferable quantities

[Review overview](README.md) · [Physics and environments](physics-and-environments.md) ·
[Matrix mapping](matrix-history.md)

The observations below retain their time resolution and their measurement
chain. Here "offset" means frequency error relative to a nominal or comparison
frequency. "Time error" means accumulated phase written in seconds. A finite
frequency secant divides a change of frequency by elapsed time. This can
establish the size of a resolved change. The peak continuous slew can be
higher, especially when the reported frequencies are gate averages or the
curve reverses between observations.

## Uncompensated quartz in PCs, audio and SDRs

### PC system clocks

- A survey of about 200 PCs found about 30% within 10 ppm in magnitude
  and about 15% exceeding 100 ppm. Its plotted absolute errors extend to
  roughly 200 ppm in magnitude. This is evidence about a particular mix of
  PC clock offsets. The older NTP 200 ppm limit is similarly an allowance
  for potential frequency error. Neither establishes audio oscillator
  behavior or tells how much frequency changes over one second. [Wouters
  and Warrington, Australian Metrologist, 2010, Fig. 1](https://metrology.asn.au/wp-content/uploads/2025/10/The-Australian-Metrologist-issue-44-2010.pdf#page=7),
  [RFC 1589 §5](https://ftp.ripe.net/rfc/rfc1589.html)
- Marouani and Dagenais used a GPS 1 PPS to count TSC cycles through an
  early Linux interrupt handler. With a Pentium III fan disconnected,
  motherboard-reported temperature rose from 28 to 47.25 °C and the
  tabulated mean clock frequency fell about 2.90 kHz on a roughly 350 MHz
  clock, about 8.3 ppm or −0.43 ppm/°C on average over that range. A
  separately tested fan-controlled Pentium II was much less sensitive to
  processor load, with the heavier load increasing measurement scatter
  through interrupt latency. Another multi-day series showed a roughly
  0.74 ppm peak-to-peak daily cycle, for which the authors suggested
  ventilation and supply as possible drivers. Board clocks, CPU
  multipliers and IRQ entry latency contribute to those measurements.
  [Marouani and Dagenais, 2008, §§3.1–3.2](https://www.dorsal.polymtl.ca/files/publications/marouani-2008.pdf)
- A continuously powered older Pentium I laptop was moved from near 0 °C
  outdoors to about 21 °C indoors. The fitted error was roughly −9.2 ppm
  cold and +1.7 ppm warm. The transition behaved differently from either
  plateau. This is a one-unit field observation with multi-hour fits.
  It does not resolve second-scale dynamics. [Ogrizović et al., 2012](https://publications.aob.rs/91/pdf/105-110.pdf)
- On a Compaq Alpha, a nearby sensor showed asymmetric roughly 1 °C
  peak-to-peak air-conditioning cycles around every half hour. The local
  fitted linear coefficient was 0.277 ppm/°C with a quadratic correction
  near 28.1 °C. The host's NTP PLL and its 16 s polling changed the
  observed amplitude and timescale. Levine's NIST study likewise separates
  clock, synchronization and network timing effects and finds oscillator
  environmental perturbations at intermediate to long averaging times.
  Shorter polling can expose more path jitter. [PC temperature compensation
  bench report](https://www.ijs.si/time/temp-compensation/),
  [Levine, J. Res. NIST, 2020](https://doi.org/10.6028/jres.125.008)
- Najafi and Wei's NSDI study evaluates a Raspberry Pi, a server, and a
  desktop of different architectures. The learned temperature correction
  reduced host clock error substantially in their tests. In the server
  garage and load cases, sensor placement changed performance, and in a
  desktop test poorly covered high temperatures raised residual error
  from about 0.1 to 0.5 ppm. The Pi direct hair-dryer test reported a
  temperature slope up to 2 °C/s with cooling about 0.2 °C/s. That is a
  deliberate thermal stress and a sensor reading. Section 5 describes
  system clock estimation with and without correction. It supports
  testing temperature history and calibration coverage, with transfer to
  sample clock slew requiring a separate measurement. [Najafi and Wei,
  NSDI 2022, §§2, 5.3–5.4](https://www.usenix.org/system/files/nsdi22-paper-najafi_1.pdf)

An exposed system timestamp, NIC clock, TSC, audio codec clock and USB
asynchronous feedback clock can refer to different hardware or software
timebases. For modem timing, determine which clock governs actual converted
sample spacing and what resampling, buffering or gap correction occurs.
Disabling NTP corrections to a host clock alone does not establish the
rate of the ADC or DAC. [Project sample timing contract](../../../docs/clock-sync.md),
[NIST computer clock statistics](https://doi.org/10.6028/jres.125.008)

### Audio sampling rates and related low-cost clocks

- DL4YHF compared a ThinkPad Z61m's internal audio with a 10 kHz reference
  derived from a 10 MHz OCXO. Fan startup visibly bends its warm-up trace.
  Forced cooling of the underside is reported to change the rate by about
  1.5 ppm over roughly 30 minutes. An E-MU 0202 USB interface began over
  2 ppm from its settled rate and became trackable after several minutes.
  The associated estimator describes 30 s Goertzel processing and
  10 s phase comparison intervals. These are community measurements on
  one unit of each kind. Their main strength is that they observe the audio
  chain rather than infer audio frequency from a host clock. [Spectrum Lab
  methods and warm-up plots](https://www.qsl.net/dl4yhf/speclab/frqcalib.htm#soundcard_drift_tests)
- Guggenberger et al. used recordings from 16 hand-held devices and found
  large differences in effective audio/video rates. Their five-minute
  moving averages in Fig. 2 suggest roughly ten minutes of warm-up,
  with nonlinear behavior early. Their cold and hot tests on three devices
  used a −20 °C freezer then a +50 °C heater. For example, the iRiver H120
  results were 71.27 and 94.37 ppm, a 23.10 ppm difference in effective rate.
  The endpoints do not give elapsed or peak transition rate. Some recorder
  pipeline offsets in the wider study reach much larger values, including
  mutually drifting videos. Treat those as end-to-end recording behavior
  where hardware clock, container and processing are potentially mixed.
  [Guggenberger, Lux and Böszörmenyi, MMM 2015, §§2.2–2.3](https://protyposis.net/files/mmm2015-timedrift-cameraready.pdf)
- Oldfield and Kendrick estimate the actual sampling frequency of
  portable recorders with correlation to a ground-truth signal stretched
  over candidate rates. The accessible AES record supports the measurement
  method and existence of variation. Gburrek et al. use a time-varying
  sampling-rate model in acoustic network synchronization. That paper
  motivates oscillator variation and tests the estimator, without
  establishing a hardware-service slew envelope. For comparison, a
  purpose-built SC-cut dual-mode reference senses its own temperature
  through a second resonance and achieved about ±0.15 ppm residual
  sample-frequency error over −45 to +95 °C. That performance belongs to
  that calibrated architecture. [AES paper 9470, public record](https://aes.org/publications/elibrary-page/?id=18026),
  [Gburrek et al., ICASSP work, author version](https://arxiv.org/abs/2110.12820),
  [Štofanik, Vretenár and Boháč, Measurement Science Review, 2005](https://www.measurement.sk/2005/S1/Stofanik.pdf)
- An independent comparison of inexpensive RTL-SDRs from cold start
  measured LO excursions of up to 4 ppm in five minutes for a plain
  reference and 0.8 ppm for a TCXO unit. After warm-up the reported
  short-term TCXO excursion was within 0.2 ppm. Longer tests logged
  temperature and daily variations. Each short-term example is a
  selected dongle, and its LTE-assisted LO estimate is an analogue for an
  RF path. It does not measure the PC audio codec. [Calvo-Palomino et al.
  study, WINTECH 2017, §§4.3–4.4 and Figs. 8–10](https://www.lenders.ch/publications/conferences/WINTECH17.pdf#page=6)
- Bednarz et al. recorded 45-minute reference-tone captures on seven
  COTS SDR configurations at 1,358 MHz and three at 5,138 MHz. They used
  a 1 s analysis window stepped by 0.1 s in the reported comparisons.
  Tests with and without an external frequency standard expose large
  setup differences. The USRP-2930 example at 1,358 MHz changes from
  hundreds of hertz of variation to a displayed scale near a tenth of
  a hertz with the standard. The accompanying simulation paper fits
  different slow trends and a fast normal marginal distribution to these
  records. The fitted slow-component error varies considerably by device,
  and some observed traces have sudden changes. The overlapping estimates
  are dependent. A fit to the frequency histogram does not establish
  temporal increment tails, performance under thermal shocks, or transfer
  to a 30 MHz SSB receiver. [Bednarz et al., Metrology and Measurement
  Systems, 2025, Part I §§3–4](https://journals.pan.pl/Content/137339/15_rev.pdf#page=5),
  [Part II, Figs. 3 and 6, Table 4](https://journals.pan.pl/Content/138014/11_2k.pdf?handler=pdf#page=6)

## CB SSB and ATS Mini V4

**Bearcat 980 SSB.** Timco measured one submitted transceiver near
27.185 MHz with one-hour stabilization at each chamber point, then keyed
it for one minute. The report publishes the worst of four readings at 15 s
intervals for each point, from −30 to +50 °C. Reported offsets ranged from
−12.53 to +19.61 ppm. The 20 and 30 °C entries are +3.11 and −3.65 ppm,
or about −0.676 ppm/°C as a between-condition secant. If a hypothetical
oscillator followed that relation quasi-statically at 0.5 °C/min, its
modeled movement would be about 0.0056 ppm/s per unit or 0.0113 ppm/s for
two units moving oppositely. At 1 °C/min the corresponding pair estimate is
0.0225 ppm/s. These calculations explain why current engineering allowances
can have a plausible order of magnitude. Comparing the worst of several
gated readings across different temperatures does not bound the peak
response within a keying interval or during the chamber transition.
[Timco report 26AUT12, 2012, p. 22](https://www.billswebspace.com/Uniden%20Bearcat%20980%20Test%20Report.pdf#page=22)

**Other CB and inexpensive HF designs.** Community comparisons report
noticeable Galaxy DX-959 pitch drift and better perceived stability in
some other rigs. There is no recorded time series in those comparisons.
A technician's heated-crystal DX-959 is a modified specimen. Its warm-up
procedure illustrates the importance of stabilization and alignment.
QRP Labs measured an early QDX shifting about 30 Hz near 14 MHz in
12 minutes and about another 60 Hz during a longer transmit/receive
sequence. Its TCXO retrofit is a different case with much smaller reported
drift. A PowerSDR SDR-1000 bench trace using a rubidium-referenced counter
moved about 850 Hz at 50 MHz over 50 minutes from cold and reversed
direction in a separate furnace-airflow run. These measurements support
an explicit warm-up and duty stratum. Transfer of their slopes to a
standard CB set or an ATS Mini requires additional evidence. [Galaxy
DX-959 review](https://cbradiomagazine.com/galaxy-dx-959-am-ssb-cb-radio-review/),
[CB comparison](https://cbradiomagazine.com/2013-cb-radio-buyers-guide/),
[Modified DX-959 technician example](https://www.youtube.com/watch?v=sRc-cNUcdoc),
[QDX manual, oscillator measurements](https://qrp-labs.com/images/qdx/manual_1_22.pdf#page=47),
[SDR-1000 counter traces](https://www.febo.com/geekworks/sdr1k/sdr1k_vf/index.html)

**ATS Mini V4.** The SI4732-based ATS Mini is a receiver. Its SSB
DSP patch and firmware per-band calibration influence the audio
pitch delivered for a known RF carrier. Board and firmware revision,
calibration, mode and clock implementation belong in the record. A
community post identifies a 32.768 kHz reference and shows input-dependent
pitch on two V1 units from touching near the antenna. That is an
observation of earlier hardware and a potential tuning or coupling
confound. It does not give a V4 thermal slew. A comparable 32.768 kHz
tuning-fork crystal's coefficient of order 0.04 ppm/°C² illustrates
curvature. At 10 °C from turnover and 1 °C/min crystal-temperature change,
the implied approximate slope is 0.013 ppm/s per crystal. Actual slope
requires identifying the installed reference and measuring the delivered
RF-to-audio conversion with the tuning and calibration held fixed.
The Matrix CB/ATS grouping is an engineering category with asymmetric
evidence. A CB transmitter and an ATS receiver each contribute according to
their own measured reference chain. [ATS Mini manual](https://esp32-si4732.github.io/ats-mini/manual.html),
[Hardware revisions](https://esp32-si4732.github.io/ats-mini/hardware.html),
[SI4732 project discussion](https://github.com/esp32-si4732/ats-mini/discussions/73),
[Epson tuning-fork analogue](https://download.epsondevice.com/td/pdf/td_xtal_32khz/FC2012AN_X1A0001710005_en.pdf)

An ATS Mini project discussion from September–November 2026 reports
that experimental firmware patches change retune behavior, reference
correction and BFO calculation. One developer attributes coarse correction
to a possibly RC internal clock and describes a separate SSB BFO
correction. Another practitioner reports different errors on 1 kHz
center-frequency steps with a fixed BFO and smaller error when holding
the center and adjusting the BFO. The proposed internal mechanism is
provisional and the developer lists unresolved patch issues. This
supports testing the assembled receiver and recording its patch state.
The observation varies tuning, so it supplies no fixed-tuned V4
thermal slew. [ATS Mini experimental patch discussion, Sept–Nov 2026](https://github.com/esp32-si4732/ats-mini/discussions/377)

## IC-7100

Icom specifies ±0.5 ppm at 430 MHz over 0–50 °C. The service manual
conditions the figure on five minutes after power-on and identifies
X2001 as a 41.344 MHz TCXO in the local-oscillator system. The specification
supports a frequency-error allowance in its stated domain. At 430 MHz
±0.5 ppm is ±215 Hz per radio. Transfer of the same fractional error to
the HF translation is a hardware-model assumption. USB transport on its
own provides no evidence that the radio's particular audio and RF
references are tied to the same oscillator. [Icom specifications](https://www.icomjapan.com/lineup/products/IC-7100EUR/#Specifications),
[IC-7100 service manual](https://xlx508.hb9gfx.ch/downloads/Icom/IC-7100/icom_ic-7100_sm.pdf)

PA2S tested one pre-owned IC-7100 in USB receive near 430 MHz, using the
43rd harmonic of a 10 MHz LPRO-101 rubidium reference and recording the
radio's demodulated audio. The first trace starts about five minutes
after turn-on and continues for about half an hour. About 30 Hz of change
occurred over the **first five minutes of that trace**, about 0.070 ppm
and a secant of 0.00023 ppm/s per unit. Two copies of that secant in
opposing directions give about 0.00047 ppm/s pairwise, or 0.014 Hz/s at
30 MHz if the same fractional change transfers. The current 0.001 ppm/s
Auto RF assumption has about a factor of two over that constructed
pairwise secant. A single short-window rate excursion could reduce or
exceed the margin. The report gives no error budget for the audio
estimator or the receive-chain transfer. [PA2S stability test, warm-up
plot and text](https://www.dx.nl/?p=1200)

The subsequent transmit/receive tests observe the received reference
between TX intervals. The record has gaps during transmit, and changes
can continue just after TX ends. With 15 s receive periods, fan speed
changes visibly coincide with frequency bends. Opening the cover reduced
observed motion in that setup. This supports TX-duty and fan-transition
tests on a closed stock unit, and a separate continuous transmit-carrier
measurement. The ARRL IC-7100 review covers receiver performance and
transmit noise versus frequency offset. Its noise plots supply no
thermal slew data. [PA2S TX/fan observations](https://www.dx.nl/?p=1200),
[ARRL QST IC-7100 review, July 2014](https://www.arrl.org/files/file/ProductReviewsForDeb/2014/pr072014.pdf)

## On-air records and their selection

WSPR spot archives expose many stations and propagation regimes. Their
frequency and drift values come from successful decodes. The transmitter,
receiver, audio timing, ionosphere and decoder all contribute.
Loss of a decoder hypothesis can remove the very excursions a wider
Matrix search would need to detect. Spot count alone cannot show
hardware, environment or unobserved event coverage. Use identified
controlled stations or a local stable injected reference to isolate
oscillator contributions. A broad spot analysis can describe
the distribution of reported composite drift after controlling for
band, decoder, and sampling of station pairs. [Taylor and Walker, WSPR
measurement description, 2010](https://www.arrl.org/files/file/History/History%20of%20QST%20Volume%201%20-%20Technology/QS11-2010-Taylor.pdf#page=2),
[7 MHz peer-reviewed propagation study, 2022, §§2–3](https://doi.org/10.3390/atmos13081340)

A 2026 amateur experiment deliberately heated and cooled a long-powered
Mini1300 transmitter and tracked reception on 40 m with an Icom radio.
Its six-hour record includes 181 transmission slots and 1,529 remote
reports from 47 receivers. Local and remote trajectories show motion
associated with the interventions, including a reversal and delayed
recovery. Agreement between receivers makes a change confined to the
local receiver less likely. The report lacks the Icom model, continuous
device temperature, calibrated frequency reference and sub-window
dynamics needed for a device-specific slew bound. It is one transmitter
intervention with correlated reports and varying propagation. The
proposed temperature coefficient is an illustrative fit assumption.
[M7SQI WSPR Reference Monitor experiment, November 2026](https://macalchemist.net/wspr-reference/wspr_reference_introduction.html)

## GPS-disciplined outputs

GPS disciplining typically uses a local oscillator to carry short-term
frequency while GPS time corrects long-term behavior through a loop.
The average bandwidth and control update cadence, PPS quantization or
corrections, antenna conditions, output synthesis and warm-up determine
how that works in a particular unit. Bare XO, TCXO, and OCXO describe
different stabilization arrangements for the local oscillator. Identify
the oscillator and output circuit in the actual unit. The name "LC-XO"
alone can refer to more than one variant. [NIST TN 2189](https://doi.org/10.6028/NIST.TN.2189),
[VIAVI LC-XO variants](https://www.viavisolutions.com/en-us/products/lc-xo-gps-disciplined-oscillator)

| Class or state | Measured or documented result | Use in history boundary design |
| --- | --- | --- |
| Hobbyist XO or voltage-controlled quartz | Sprenger's White Rabbit prototype describes a PPS-disciplined VCXO with DAC-controlled 10 MHz and PPS outputs. An Arduino practitioner design documents a VCXO and digital loop. The design descriptions demonstrate available topologies. They do not establish the short-window slew distribution of a bare-XO GPSDO population. | Highest uncertainty among the locked presets. Measure the quartz-controlled output with an independent reference, under fan changes and the actual antenna geometry. Verify the local part and distinguish the commanded synthesizer frequency. |
| Locked TCXO GPSDO | A rubidium-referenced Leo Bodnar bench evaluation found a loop time constant near 15 s and excursions of order 2 ppb in its one-second record. Estévez measured a DF9NP VCTCXO unit against a Vectron device, with 100 Hz phase reporting and 10 Hz PLL bandwidth. ADEV was around 10⁻¹⁰ from about 1 to 100 s, dropping above about 100 s. The author excluded suspected loss-of-lock phase jumps. | Direct caution against assigning universal bounds to the class. The Matrix absolute pair allowance is 0.1 ppb, much smaller than the scale of some one-second counter observations. Those records include measurement and reference error. ADEV characterizes variation with averaging and does not verify an absolute limit. |
| Locked OCXO GPSDO | NIST's simultaneous two-60-day comparison of four GPSDOs (two OCXO and two rubidium) measured 1 PPS and 10 MHz. Their short- and long-term order differs in the data. In NIST's separate thermal study an OCXO-based unit's PPS time error moved roughly −5→−59→+105 ns in a controlled warming, cooling and return cycle, lagging air temperature by about 15 minutes. Other tested units had no noticeable effect under some rapid chamber changes. | PPS time error and 10 MHz frequency require separate qualification. Low noise and a long run under laboratory conditions do not establish immunity to a short thermal shock. |
| Different ovens and servo settings | A NIST 2023 study exposed two single-oven GPSDCs and one double-oven unit to temperatures from +5 to +45 °C. It used 1 Hz PPS comparisons and derives frequency with 100 s, 900 s and 12 h averages in different figures. In holdover the single-oven devices changed about 17–24 ppb across the chamber sweep. Locked thermal steps with different loop gains produce different excursions and recovery, with quantized PPS jumps in some extreme tests. | Model the actual control state and observed output. A thermal PPS transient can include receiver delay or firmware steering. A measured PPS step does not automatically imply the same step on the RF reference. |
| OCXO warm-up, GNSS outage and relock | Beuster et al. tested two Jackson Labs LC_XO OCXO variants and two Furuno GF-8805 devices. After >72 h locked, PPS timing-error σ reached 28 ns in one pair versus 1 ns in the other. The relative short-term order was different from the long-term order. In 24 h outages, reported 10 MHz maximum time errors were 41.3 and 21.9 μs. After reacquisition PPS recovered while 10 MHz retained accumulated phase error. Vibration and powered UAV electronics also differentiated the devices. | Acquire, hold, free-run and relock are distinct search regimes. A phase continuity assumption must be verified on the feed the modem actually uses. The four tested units do not estimate all OCXO holdovers. |
| Learned holdover | A 10 MHz VC-TCXO design tested a roughly ±1.2 °C thermal sweep, yielding a maximum reported coefficient of 3.5 ppb/°C. Its outdoors low-signal test entered and left holdover 11 times within five minutes, so the authors caution about the estimate. A 2025 OX36D OCXO study considered training periods to 96 hours and modeled temperature linearly in its small ambient range. A 2025 PTTI modeling paper finds the drift-fit interval depends on frequency-noise type and forecast horizon. | Evaluate time since lock, retained training, allowed temperature range, independent reference and loss-of-fix conditions. Linear or learned compensation is testable. Extrapolation across unseen states is uncertain. |

Sources for those rows, in order.

1. [Sprenger, University of Pavia thesis abstract](https://unitesi.unipv.it/handle/20.500.14239/14845),
   [Arduino GPSDO practitioner project](https://github.com/dfannin/gpsdo/blob/master/README.md).
2. [Rubidium-referenced Leo Bodnar evaluation, Figs. 3–6](https://leobodnar.com/files/Informal%20Evaluation%20of%20a%20Leo%20Bodnar%20GPS%20Frequency%20Reference.pdf),
   [Estévez, 10 MHz phase measurement and ADEV](https://destevez.net/2019/11/measuring-the-allan-deviation-of-a-gpsdo-with-an-sdr/).
3. [Lombardi et al., NIST GPSDO characterization](https://www.nist.gov/publications/characterizing-performance-gps-disciplined-oscillators-respect-utcnist),
   [Novick et al., PTTI 2023, transient environmental effects](https://tsapps.nist.gov/publication/get_pdf.cfm?pub_id=936216).
4. [Novick, Clark and Matsakis, EFTF/IFCS 2023, Figs. 5–12](https://doi.org/10.1109/EFTF/FC557587.2023.10272190),
   [NIST-hosted full text](https://tf.nist.gov/general/pdf/3226.pdf).
5. [Beuster, Andrich and Giehl, EFTF 2024](https://doi.org/10.1109/EFTF61992.2024.10722561),
   [Author version, Figs. 2–8 and Table I](https://arxiv.org/html/2406.16037v1).
6. [VC-TCXO system, Sensors 2022, §6](https://doi.org/10.3390/s22093135),
   [OCXO holdover, Electronics 2025, §4](https://doi.org/10.3390/electronics14142870),
   [Prediction noise model, PTTI 2025, public abstract](https://www.ion.org/publications/abstract.cfm?articleID=19958).

NIST also summarized ten GPSDOs from different manufacturers. At a
one-second averaging time, the reported overlapping ADEV examples from
quartz models range from 10⁻¹² to 5×10⁻¹⁰ where data were available.
The minute-average values for those models were of order 10⁻¹¹ or
smaller. This demonstrates why a long-term locked rating or another
unit's short-term result cannot establish a particular product's
subsecond behavior. [Lombardi, frequency and time uncertainty of GPSDOs,
Table 2 and §§5–6](https://tf.nist.gov/general/pdf/2871.pdf#page=7)

The available literature is strongest on precision commercial GPSDCs and
selected developer units. A starter set of useful published GPSDO,
radio and audio traces is available as figures. No directly reusable
raw time series covering these device and environment combinations was
verified in this review. For example, the [DF9NP analysis notebook](https://github.com/daniestevez/jupyter_notebooks/blob/master/eshail2/qo100_lo/GPSDO.ipynb)
loads a separate binary phase file unavailable at that repository path.
The [NIST GPS archive](https://www.nist.gov/pml/time-and-frequency-division/services/gps-data-archive)
contains GPS satellite data relative to UTC(NIST), a different observable
from the installed GPSDO's local output. The NIST 2025 public VC/OCXO
workbook covers about 0.7 years of baseline-corrected tuning sensitivity
drift, including gaps. It informs aging of the control path and does not
measure live output frequency under a transient. Any figure-based reanalysis
should preserve pixel and gate uncertainty, range and signal state. A
population claim needs additional independent units and installations.
[NIST VC/OCXO tuning-sensitivity dataset](https://data.nist.gov/od/id/mds2-3747)
The [public Arduino Due counter example](../../../_appraisal/oscillator/Sol-6.2/pps-counter-check.md)
uses one fixed-installation free-running clock counted against GPS PPS.
It supports a worked demonstration of short-window measurement artifacts.
The raw data carry no named-device or environmental qualification.

## Comparable arithmetic for published excursions

For a reported frequency change Δf over duration Δt near nominal f₀, use
`|Δf| × 10⁶ / (f₀ × Δt)` in ppm/s. A reported fractional excursion in
ppm already includes the normalization. Use elapsed observation time for
a secant and the full reporting interval for an excursion that occurred
somewhere inside that interval. These examples differ in observable and
conditions. The last column scales a **single-device** fractional result
by 30 MHz to show what the same fractional motion would imply on a
30 MHz translation. For an audio-only device use the audio tone instead.

| Published observation | Reported change and interval | Approximate scale, ppm/s | Hypothetical 30 MHz scale, Hz/s |
| --- | --- | ---: | ---: |
| ThinkPad audio, directed cooling | 1.5 ppm in about 1,800 s | 0.00083 | 0.025 |
| RTL-SDR plain reference, cold start | 4 ppm excursion within 300 s | 0.013 | 0.40 |
| RTL-SDR TCXO, cold start | 0.8 ppm excursion within 300 s | 0.0027 | 0.080 |
| QDX early version, cold start | About 30 Hz near 14 MHz over 720 s | 0.0030 | 0.089 |
| SDR-1000, cold start | About 850 Hz at 50 MHz over 3,000 s | 0.0057 | 0.17 |
| IC-7100, early warmed receive | About 30 Hz at 430 MHz over 300 s | 0.00023 | 0.0070 |

The plain RTL-SDR result illustrates how a pair of identical opposing
secants could exceed the crystal Auto reference allowance. It is a
cold-start RF observation rather than an ordinary HVAC audio result.
The crystal and TCXO dongle comparison indicates differences even
at the same temperature-testing timescale. Its two units cannot
establish a universal TCXO reduction factor. The IC-7100 line illustrates
a lower measured scale for this specific trace and its interval.
The published GPSDO PPS time changes, frequency noise statistics and
static specifications above do not furnish comparable slew secants
without resolving changes in frequency on a common timebase.

Sources for this table. [ThinkPad measurements](https://www.qsl.net/dl4yhf/speclab/frqcalib.htm#soundcard_drift_tests),
[RTL-SDR, §4.3](https://www.lenders.ch/publications/conferences/WINTECH17.pdf#page=6),
[QDX manual, p. 47](https://qrp-labs.com/images/qdx/manual_1_22.pdf#page=47),
[SDR-1000 counter trace](https://www.febo.com/geekworks/sdr1k/sdr1k_vf/index.html),
[IC-7100 receive trace and report](https://www.dx.nl/?p=1200)
