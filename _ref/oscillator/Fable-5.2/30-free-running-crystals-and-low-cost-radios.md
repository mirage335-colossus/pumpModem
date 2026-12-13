# Plain crystals slew fastest under their own heat

12 December 2026. Built from four evidence reviews ([review-free-running-computer-audio-clocks][rev-pc] and [review-low-cost-ssb-radio-references][rev-ssb] in full; the free-running, CB and Si4732 material of the gap-closing [review-radio-frequency-time-traces][rev-trace]; sections 1 and 3–7 of the gap-closing [review-recent-literature-thermal-dynamics-and-device-drift][rev-recent] as far as they concern uncompensated crystals) and from two measurements made in this pass (the [WSPR drift census][census] and a one-laptop [clock-pair run][pair]); no new web research was done.

A free-running crystal that has been powered for hours indoors changes frequency at **0.007–0.14 ppb/s** over windows from five minutes to a day (rows 1–8 of Table 1, one or two units each; row 8 is an outdoor fit with no stated window). The fastest measured rates all come from a device heating itself: **13–19 ppb/s** averaged over the first five minutes from cold (one receiver dongle, three microcontroller boards), **11 ppb/s** ten seconds after key-up (one SDR board), and at least **37 ppb/s** over the first ten seconds of one oscillator powered on at the cold end of its range. No room, heating, ventilation and air-conditioning (HVAC) or weather effect was measured above about 1.2 ppb/s over a known window, apart from one outdoor reading that cannot be assigned to a device. For CB SSB radios and ATS/Si4732 receivers, **three rounds of searching found no frequency-against-time measurement at all**. That class rests on one type-approval table (one radio: −12.5 to +19.6 ppm over −30 to +50 °C, steepest slope −0.68 ppm/°C), on forum reports of 100–400 Hz of cold-to-warm movement, and on analogue plain-crystal HF equipment measured at 2–6 ppb/s over 10–50 minutes. Si4732 receivers add retune-dependent steps of up to about 13.5 ppm, which no slew figure describes. Rate rises as the averaging window shrinks in every source, and nothing resolves these devices below about ten seconds. A census of 176 million WSPR spots made in this pass shows transmitters drifting five to twenty-five times more often than receivers, but it cannot see anything faster than 1.5–11 ppb/s on the six tabulated bands (about 22 ppb/s on 1.8 MHz). The "±200 ppm" label holds for crystal-referenced system and RF clocks and fails for 3 of 21 GPS-measured audio paths and for both ceramic-resonator boards measured. All rates are for one unit. Judging the planner's allowances is left to the [allowances note][note50].

## Findings in brief

1. **Settled, class (a).** 0.007–0.14 ppb/s over 5 min to 24 h (rows 1–8 of Table 1, one or two units each, one outdoor). A hot dongle following daily temperature reaches 0.36 ppb/s as a modelled peak.
2. **Rooms and weather are slow.** Fan transitions: 0.8–1.2 ppb/s over 15 s to 30 min (three units). One outdoor LNB: 2.9 ppm across a clear day, at most 0.11 ppb/s as a secant and 2.6 ppb/s as a modelled sun step. No class (a) clock was measured in a vehicle, and nothing in deliberate shade or under changing humidity; the CB vehicle figures are anecdotal or [A/C] only.
3. **Self-heating sets the peaks.** From cold: 13.3 ppb/s over 5 min (one dongle) and 14–19 ppb/s (three boards). After key-up: 11.25 ppb/s at 10 s, 4.3 at 60 s, 0.7 at 7 min (one SDR board, read from a plot). A canned oscillator at power-on: 2.5 ppb/s over 20 s at room temperature and at least 37 ppb/s over 10 s at the cold extreme (one unit, plot).
4. **Beside a power amplifier** the figures are a maker's curves for a small module (22–87 ppb/s over 2 s at +15 dBm) and patents (about 125–150 ppb/s over the first second; 600 ppb/s assumed). None comes from an HF or CB radio.
5. **CB SSB and Si4732 receivers have no frequency-against-time measurement.** The largest claim is anecdotal: −600 Hz in 15–20 min on one radio's own display, 18–25 ppb/s.
6. **CB radios otherwise.** One type-approval table (one unit) with slopes of −0.61 to −0.68 ppm/°C between 0 and 30 °C. Forum reports of 100–400 Hz cold to warm, 30–50 Hz for the best radios and 1 kHz with a modified clarifier. Two warmed radios in a vehicle at 50 Hz per day (0.04 ppb/s).
7. **Analogues.** Plain-crystal HF equipment: 2.0–5.7 ppb/s over 12–50 min of warm-up or 5 W duty cycling (three units); 0.12 ppb/s over 7 h once settled (one receiver).
8. **Si4732 error is mostly not slew.** About ±200 Hz across 1 kHz tuning steps even with an external reference clock; a 340 Hz change (13.5 ppm) after tuning away and back; a smallest correction step of "around 20-30ppm" by a firmware author's account.
9. **Window.** The shortest resolved window is 10 s for class (a), 2 s for an analogue module, about 5 min for PC clocks and none for CB radios. The two short traces found are not single exponentials, so long-window secants understate the first seconds by more than the first-round review assumed.
10. **Steps** occur in both classes and are barely counted: 0.3 ppm at a furnace start, −0.1 ppm (crystal) and −4.8 ppm (ceramic) on switching a 33 mA load, activity dips of about 3 ppm in 3 or 4 of 32 oscillators, and a sudden drop minutes after a cold start in 8 of 16 oscillators of one make.
11. **WSPR census.** On 14 MHz, 9.3 % of transmissions and 1.2 % of receive intervals show drift of at least 0.48 ppb/s; 59 % of transmitting station-weeks never do and 4.8 % nearly always do. The census is censored above 2.9 ppb/s on 14 MHz and cannot be assigned to a reference class.
12. **Static offsets.** Every reference-traceable crystal measurement of a PC, server, board or SDR lies within ±105 ppm. Audio paths: 3 of 21 outside ±200 ppm (+274 to +417 ppm). The one CB table stays inside ±20 ppm by 0.4 ppm; anecdotes run to +31 and 62.5 ppm.
13. **Non-AT time bases.** A 32.768 kHz tuning fork 20 °C from its turnover has a slope of 0.8–1.6 ppm/°C; the measured and datasheet coefficients differ by a factor of two. One ceramic resonator measured −8.7 ppm/°C and −761 ppm. In one laptop the tuning-fork clock moved against the system crystal at tens of ppb/s over 30–300 s.
14. **Slopes in place.** 0.04–0.68 ppm/°C at ordinary temperatures across fifteen measured sets; three recent sets agree on 0.2–0.3 ppm/°C near room temperature.

## How to read the figures

- **Slew** is the rate of change of fractional frequency, in parts per billion per second (ppb/s). 1 ppb/s is 0.027 Hz/s at 27 MHz and 9.75 Hz/s at a 9750 MHz LNB oscillator [review-derived]. 1 ppm per five minutes is 3.3 ppb/s [derived: 1000 ÷ 300]. **Offset** is the static error from nominal, in ppm. A **step** is a change faster than the measurement resolves. A tolerance, an offset or an Allan-type deviation (a statistical scatter between adjacent averages) is never used as a rate.
- All rates are fractional and for **one unit** against a reference, unless "pairwise" is written. Two units moving in opposite directions add. No input measured a pairwise distribution.
- A **secant** is a change divided by the window it was seen over. It is a lower bound on the peak rate inside that window.
- **Basis codes.** **M**: the source measured both the change and the window, or the rate was read off a trace. **D**: derived, as a slope multiplied by an assumed temperature ramp, a change divided by an assumed duration, or an assumed curve shape. **X**: not a measurement (simulation, specification limit, design assumption or patent illustration).
- **Evidence classes**, as the reviews assigned them: **[P]** peer-reviewed (workshop, conference and thesis marked); **[preprint]**; **[S]** standard, rule or regulatory test report; **[M]** manufacturer document; **[M-pat]** patent; **[L]** laboratory-style review with a stated method; **[C]** community bench measurement with a stated reference or instrument; **[A]** anecdote or forum statement.
- **[review-derived]** is arithmetic done in a review and reproduced by that review's script in [literature-checks][checks]. **[derived]** is arithmetic done here, shown in place. "Plot" marks a value a review read off a published figure by eye; the recent-literature review rates such readings at ±20–30 %.
- **Terms.** A *free-running* crystal has no temperature compensation, no oven and no external discipline; a *TCXO* is a temperature-compensated crystal oscillator. *AT-cut* is the usual megahertz quartz cut. Its frequency follows a cubic in temperature, and its local slope (the *temperature coefficient*, ppm/°C) depends on cut angle and temperature. A *tuning fork* is the 32.768 kHz watch crystal, which follows a parabola. A *PLL* (phase-locked loop) multiplies a reference up to the working frequency. An *LNB* is a satellite-dish downconverter whose 25 or 27 MHz crystal is multiplied to 9750 MHz, which makes small fractional changes easy to see. *Key-down* means the transmitter is on. *WSPR* is a two-minute amateur beacon mode whose decoder reports a linear drift for each transmission.
- **Class membership** follows the reviews. Class (a): PC, server, single-board-computer, phone and audio clocks, SDR dongles and boards, LNB and transverter crystals, microcontroller boards. Class (b): CB SSB sets and Si4732-type receivers, with plain-crystal HF kits, one portable SSB receiver, one plain-crystal SDR transceiver and non-TCXO amateur transceiver specifications as analogues. RTL-SDR dongles appear in both class reviews.
- The reviews are called the PC review, the SSB review (both first round), the trace review and the recent-literature review (both gap-closing).

## Free-running crystals: quiet when settled, fast when self-heated

Every measured unit of this class stayed at or below 0.14 ppb/s once it had been on for hours in a room. Fan and load events measured 0.8–3 ppb/s. Only the device's own heat produced more. Table 1 lists every rate in the inputs for class (a).

**Table 1. Class (a): rates by condition.** One unit unless stated.

| # | Condition | Device (units); reference | Observation; window | ppb/s | Basis | Class, source |
|---|---|---|---|---|---|---|
| 1 | Settled | Server (1); caesium ensemble | Diurnal variation 0.2 ppm peak to peak; 24 h | 0.007 peak | D: sinusoid assumed | [P] [Levine 2020][levine] |
| 2 | Settled | Server (1); not stated in the review | About 1.0 ppm per day, roughly linear | 0.012 | M | [P, workshop preprint] [Wang and Li 2019][wangli] |
| 3 | Settled, machine room held within 2 °C | PC (1); GPS-synchronised capture card | Oscillation of about 0.05 ppm, period 100–200 min, cause unresolved | 0.03–0.05 peak | D: sinusoid of that amplitude assumed | [P] [Veitch et al. 2004][veitch] |
| 4 | Settled, room on a heating schedule | Raspberry Pi 3 and 3B (1 each); GPS PPS | 1.88 ppm daily range; about 1 ppm over a 6.25 h rise of 3.3 °C | ≥0.044 | M/D: daily range assumed crossed in 12 h | [C] [NTPsec][ntpsec-heat], [Pivarnik 2025][pivarnik] |
| 5 | Settled, ambient rising | Rack server (1); GPS PPS | About 0.5 ppm per hour | 0.14 | M, 1 h | [P] [Najafi and Wei 2022 (Graham)][graham] |
| 6 | Settled, after 20 min warm-up | ADALM-Pluto SDR board (1); instrument not isolated | About 100 Hz at 502.001 MHz in 60 min | 0.055 | M | [M] [Analog Devices wiki][pluto-wiki] |
| 7 | Settled indoors after 40–45 min | Octagon OTLSO LNB, 27 MHz crystal (1); instrument not stated | 1 Hz per 5 min at 27 MHz | 0.123 | M, 5 min | [C] [ZS6BTE][zs6bte] |
| 8 | Outdoors, one capture | Inverto 5928 LNB, 25 MHz crystal (1); HackRF with OCXO | Fitted −0.2960 Hz/s at 9750 MHz; window not stated | 0.030 | M, one fit | [C] [SARA list][sara] |
| 9 | Warm environment, daily cycle | RTL-SDR without TCXO (1); LTE base stations | ±5 ppm daily over 90 h, device above 50 °C at times | 0.36 peak | D: 24 h sinusoid assumed | [P, workshop] [LTESS-track][ltess] |
| 10 | Slow ambient ramp | 32 canned 25 MHz oscillators; rubidium | Slopes of −0.2 to −0.3 ppm/°C near room temperature × the paper's 7 °C/h test ramp | 0.39–0.58 (1.9–2.2 on cold-end slopes) | D: slope × ramp | [P] [Haapala et al. 2020][haapala] |
| 11 | Air-conditioning cycle, server room | Desktop and rack server (2); rubidium PPS | Bump near an averaging time of 200 s, "well under 0.1 ppm" | 0.16–1.6 peak | D: amplitude 0.01–0.05 ppm and period 200–400 s assumed | [P] [Ridoux et al. 2012][ridoux] |
| 12 | Forced airflow | Notebook audio clock (1); OCXO | 1.5 ppm in 30 min with a fan under the laptop | 0.83 | M, 30 min | [C] [DL4YHF][dl4yhf] |
| 13 | Fan stops after transmitting | IC-746PRO, standard 32 MHz crystal with a clip-on 40 °C heater (1); GPSDO-controlled counter | About 10 Hz down at 144 MHz in each receive minute; under 2–3 Hz in each transmit minute | 1.16; <0.35 | M, 60 s | [C] [ON7EQ][on7eq] |
| 14 | Fan start and stop during 75 W key-down | IC-9700, uncompensated 49.152 MHz VCXO (1); GPS-derived house standard | +18 Hz, then −21 Hz, per 15 s at 1241.1 MHz | +0.97; −1.13 | M, 15 s | [L] [AB4OJ][ab4oj-9700] |
| 15 | HVAC cycling, generic | AT crystal of 0.06–1 ppm/°C | ±0.5 to ±2 °C sinusoid at the crystal every 10–20 min | 0.16–10 peak | D: model only; no source measures this | [PC review][rev-pc] |
| 16 | Load change | Rack server (1); rubidium PPS | Under 1 ppm (0.6 on the figure) per 90-min period of 95 % CPU load | ≥0.11; <3.3 | M secant; the upper figure holds only if the whole change fell within 5 min | [P] [Ridoux et al. 2012][ridoux] |
| 17 | Load change | Pentium 4 desktop (1); an unreferenced PC | 3.2 ppm peak to peak for a 5 °C swing | 0.44–1.8 | D: half-cycle of 30 min to 2 h assumed | [P] [Murdoch 2006][murdoch] |
| 18 | Processor load | Moto G6 phone (1); USRP N210 | 7 kHz at 2.4 GHz (2.8–2.9 ppm) for +10 °C on the phone's sensor in a 15-min game test | ≥3.1–3.2 | M secant; rise time not stated | [P, conference] [Givehchian et al. 2022][givehchian] |
| 19 | Handset beside its transmitter | Handset crystal (US 7,012,563); handset TCXO (US 8,847,819, the 10–20 figure) | 5 assumed as the normal ceiling; 10–20 stated as harmful for a handset TCXO; ±30 applied as an "extreme" test ramp | 5; 10–20; 30 | X: design figures | [M-pat] [US 7,012,563][us7012563], [US 8,847,819][us8847819] |
| 20 | Cellular-IoT device | Simulation model | 0.010 ppm/s idle, 0.025 ppm/s transmitting at 23 dBm | 10; 25 | X: assumption, no measurement cited | [S] [3GPP TR 45.820][tr45820] |
| 21 | Cold start | RTL-SDR without TCXO (1); LTE base stations, 1 s estimates | At most 4 ppm in the first 5 min; settled after about 20 min near 40 °C | 13.3 | M secant, 5 min | [P, workshop] [LTESS-track][ltess] |
| 22 | Cold start, same unit | — | Exponential with a time constant of 10–2 min fitted to row 21 | 17–36 initial | D: shape assumed | [PC review][rev-pc] |
| 23 | Self-heating from power-on | ESP32-C3 boards (3 plotted of 12); USRP B200 and B210 | 10–14 kHz at 2.44 GHz (4.1–5.7 ppm) while the chip sensor rose from 30 to 56 °C in 5 min | 14–19 | M secant, 5 min (plot) | [preprint] [Albousayri and Hamdaoui 2026][albousayri] |
| 24 | Warm-up | LoRa shields (10); USRP N210 by cable | 200–600 Hz at 868.1 MHz in 20 min; 300–400 Hz of the largest falls in the first 5 min | 0.19–0.58; 1.2–1.5 | M secants (plot) | [preprint] [Shen et al.][shen] |
| 25 | Power-on, room temperature | Canned 25 MHz oscillator (1 plotted of 32); rubidium | Residual +80 to +100 ppb at start, +40 at 20 s, +20 at 40 s; settling visible to 100–180 s | 2.5 over the first 20 s, then 1 | M (plot) | [P] [Haapala et al. 2020][haapala] |
| 26 | Power-on at the cold extreme | Same study, steepest slope | Residual −110 ppb at 10 s, −70 at 20 s, −40 at 40 s, −20 at 80 s; total 400–480 ppb from a fitted 0.4 °C self-heating rise; first seconds off scale | ≥37 over the first 10 s; then 4, 1.5, 0.5 | M (plot) with a fitted total | [P] [Haapala et al. 2020][haapala] |
| 27 | Cold start | USB audio interface E-MU 0202 (1); OCXO | More than 2 ppm from cold; duration not stated | 1.1–6.7 | D: 30–5 min assumed | [C] [DL4YHF][dl4yhf] |
| 28 | Cold start | Linux PC (1); reference pulse | About 11 ppm after power-up; duration not given | 3.1–12 | D: 60–15 min assumed | [C] [NTP FAQ][ntpfaq] |
| 29 | Warm-up | HackRF One against a transmitter (a pair); none | 700–1000 Hz at 434 MHz in 10 min | 2.7–3.8 pairwise | M, no reference | [A] [hackrf-dev][hackrf] |
| 30 | Power-up or wake-up | Simulated audio clock | +10 ppm relaxing over about 5 min | 33 secant; about 62 initial | X: simulation parameters | [P] [Gburrek et al. 2022][gburrek] |
| 31 | Key-up at full drive | ADALM-Pluto, unmodified reference (1); instrument not stated; repeated with consistent results | Rate plot at 2400 MHz: −27, −18, −12, −10.3, −9.0, −6.3, −4.7, −1.7 Hz/s at 10, 20, 30, 60, 90, 120, 180, 420 s; 367 ppb in the first 60 s, 950 ppb in 420 s | 11.25, 7.5, 5.0, 4.3, 3.75, 2.6, 1.9, 0.7 | M trace (plot) | [C] [DD1US][dd1us] |
| 32 | 30 s on, 30 s off CW | Down East Microwave transverters (2); not stated | About 300 Hz by the end of 15 min | 0.37 at 902 MHz; 0.26 at 1296 MHz | M secant, 15 min | [C] [W6PQL][w6pql] |
| 33 | Key-down beside a +15 dBm amplifier | SX1261/SX1262 reference boards, 2.0 × 1.6 mm crystal; maker's curves | 20–80 Hz/s at 915 MHz over the first 2 s; 10–30 Hz/s with cuts around the crystal | 22–87; 11–33 | M, as read from the maker's figures by a peer-reviewed paper | [M via P] [Hofmann et al. 2021][hofmann], [Semtech AN1200.37][semtech37] |
| 34 | Amplifier enabled, about 22 dBm | 32 MHz crystal clock | About −4 Hz at 32 MHz within about 1 s (figure); "of the order of 0.15 ppm" in a one-second transmission (statement) | about 125; about 150 | X: patent illustration and statement | [M-pat] [US 11,239,796][us11239796], [US 10,944,359][us10944359] |
| 35 | Worst-case design assumption | Crystal of 0.6 ppm/°C heated at 1 °C/s | 2 kHz within a 3.3 s message | 600 | X: assumption | [M-pat] [US 10,708,875][us10708875] |
| 36 | Outdoors, clear day | Universal Ku LNB on a dish (1; PLL or DRO type not stated); Starlink carriers | Offset −62 kHz in the early morning to −34 kHz by 14:30 (2.87 ppm); −63 to −53 kHz on an overcast day (about 1 ppm) | 0.09–0.11 | M excursion; 7–9 h assumed | [C, preprint] [Passmore 2026][passmore] |
| 37 | Sun step, same unit | — | Fitted one-node model: time constant 15 min, −0.14 ppm/°C, 0.021 °C per W/m² | 0.64, 1.84, 2.57 initial for 200, 574, 800 W/m² | Model consequence, not an observation | [C, preprint] [Passmore 2026][passmore] |
| 38 | Outdoors, 25 h | Unmodified PLL LNB (1); software beacon lock | ±10 kHz at 9750 MHz (±1.03 ppm) | ≥0.046 | M excursion; 12.5 h traverse assumed | [C/A] [AMSAT-DL forum][amsat-octagon] |
| 39 | Outdoors at night, warming | TCXO LNB feeding an RTL-SDR without TCXO (1 system); moonbounce beacon | 2–3 kHz at 10 368 MHz in 3–4 min, reversing | 0.85–1.7 if the LNB moved; 13.5–27 if the dongle did | M; attribution open | [C] [N1BUG][n1bug] |
| 40 | Cloud shades a sunlit node | Sensor node in a light plastic case; on-board sensor | More than 8 °C in 5 min (over 1.6 °C/min); no frequency reported | 5.3–27 | D: × 0.2–1.0 ppm/°C | [P] [Elsts et al. 2018][elsts2018] |
| 41 | Outdoor fast ramp | Mica2 crystal, −0.11 and −0.16 ppm/°C (2) | × 5 °C/min, an alpine deployment's specification for the environment | 9–14 | D | [P, thesis] [Sommer 2011][sommer] |
| 42 | Outdoor or vehicle, generic | AT crystal of 0.04–1 ppm/°C | × 0.5–1 °C/min; × 5 °C/min (a vendor's test ramps) | 0.3–17; 3–83 | D | [M] [SiTime blog][sitime-blog] |
| 43 | From a freezer, under a lamp | RTL-SDR R820T (1); broadcast signal | 58 → 72 ppm in 30 min | 7.8; 18–47 initial | M secant; D: exponential of 15–5 min assumed | [C, weak reference] [rtl-sdr.com][rtlsdr-us] |
| 44 | From a refrigerator | RTL-SDR (1); 152.85 MHz control channel | 6–7 ppm in 30 min | 3.3–3.9 | M secant | [C, weak reference] [rtl-sdr.com][rtlsdr-tag] |
| 45 | Hair dryer, 2 °C/s at the sensor | Raspberry Pi (1); GPS PPS | Frequency slew not reported | 78–2000 | D upper bound: crystal assumed to follow the sensor at 0.039–1 ppm/°C | [P] [Najafi and Wei 2022 (Graham)][graham] |

### Reading by condition

**Settled (rows 1–10).** The measured values span a factor of about 50 between units. Stability statistics agree with them without being rates: two PCs and one server held Allan-type deviations below 1 ppm at every averaging time above about 10 s, and below 0.1 ppm at all scales for Veitch's one host and at large scales for Ridoux's desktop and rack server ([Veitch et al.][veitch], [Ridoux et al.][ridoux]; the free-running review's own summary states the stronger "below 0.1 ppm" for all four). Sixty-nine identical lab PCs moved by 1.29–7.33 ppm (mean 2.28) over 12 h windows in a remote estimate that includes network noise ([P], [Kohno et al. 2005][kohno]). An unconditioned office moved one PC by more than 1 ppm within a week ([C], [NTP FAQ][ntpfaq]). One crystal-clocked Arduino ranged over 0.3 ppm in 18 h and 3.7 ppm over several days that included direct sunlight ([C], [jorisvr.nl][jorisvr]). The worst users of a satellite transponder's FT8 channel drift about 0.5 Hz/s for several minutes, which is 0.048 or 0.21 ppb/s depending on which link moved; the source does not say ([C], [PA1EJO][pa1ejo]).

**HVAC and airflow (rows 11–15).** Three units have a measured rate, all boxed equipment near a fan: a laptop, and two transceivers whose references are uncompensated. No bare board was measured under HVAC cycling. One server showed "many rapid frequency changes" when the laboratory cooling switched mode, not quantified ([Levine 2020][levine]). One SDR receiver was nearly drift-free at constant room temperature and showed drift as narrow-band noise once the central heating came on ([C], [DL4YHF][dl4yhf-ebnaut]). On the LNB slope of −0.14 ppm/°C a 1 °C air cycle gives at most 0.2–0.5 ppb/s ([review-derived], assumed scenario, [trace review][rev-trace]). Row 15's upper corner assumes ±2 °C at the crystal; the [environments note][note20] puts thermostat air at 1.29 °C peak to peak on average and 0.02–0.07 °C/min inside a case.

**Load change (rows 16–20).** With the fan running, one Pentium II moved +0.91 ppm between an hour of light load and an hour of heavy load; with the fan disconnected it moved −8.3 ppm as the CPU went from 28 to 47.25 °C, over an unstated time ([P], [Marouani and Dagenais 2008][marouani]). Two PCs moved −0.059 to +0.25 ppm and −0.11 to +0.22 ppm for a load-induced 1–1.5 °C ([Murdoch 2006][murdoch]). A later paper says skew changes steeply when CPU load starts and gives no magnitude ([P], [Zander and Murdoch 2008][zander]). An idle phone put in a pocket peaked at 2 kHz, 0.81–0.83 ppm ([Givehchian et al.][givehchian]). A datacentre cooling incident drove oscillators beyond the configured drift bound, with no figures published ([P], [Sundial][sundial]). Rows 19 and 20 are design figures.

**Warm-up and cold start (rows 21–30).** How much a device heats itself sets the size: 0.4 °C for a canned oscillator, about 15 °C above ambient for a dongle after about 20 minutes, 26 °C in five minutes at the chip sensor of a small 2.4 GHz board (5.2 °C/min). A dongle warms only while operating, not while merely plugged in ([C], [Kalberla 2015][kalberla]). LNB crystals were unusable for narrow-band work for 20 minutes and settled in 30–45 ([ZS6BTE][zs6bte]; [A] [GM8OTI][gm8oti], [OZ1BXM][oz1bxm]). Without a window: a stock Pluto with a stock LNB drifted about 25 kHz after switch-on, 2.56 ppm if all in the LNB ([A], [DK7AC][dk7ac]); a dongle read 36 ppm and settled near 40 ([A], [SatNOGS forum][satnogs]); an SDR-IQ moved 32 ppb after start-up ([DL4YHF][dl4yhf-ebnaut]); an audio interface drifts by less than 1 ppm once warm ([DL4YHF][dl4yhf]). The one paired comparison gives a TCXO dongle 0.8 ppm in its first five minutes against 4 ppm for the plain one ([LTESS-track][ltess]).

**Transmit duty and key-down (rows 31–35).** The Pluto trace is the only time-resolved key-down record of a free-running crystal in the inputs. Another operator noted about six times less on 70 cm in hertz, which is the same fractional rate [derived: 2400 ÷ 435 = 5.5]. The module figures of row 33 hold for a tiny crystal beside a +15 dBm amplifier; a CB or low-power HF rig has a larger crystal farther from 10–1000 times more dissipation ([SSB review][rev-ssb]). Sigfox device rules budget 30 Hz/s over the first 320 ms or 20 Hz/s over 1.76 s, the LoRa limit in the same application note is ±40.69 Hz after 400 and 700 ms, and both documents prescribe a thermal barrier for any plain crystal ([S/M], limits, [Sigfox guidelines][sigfox], [ST AN5646][st-an5646]). One patent says an oscillator responds to amplifier switching above 10 Hz and even above 1 kHz, without magnitude ([M-pat], [US 9,197,254][us9197254]). Self-heating has three time scales in these sources: seconds (die, nearby board, supply sag), a few minutes (the Pluto's tail near 200 s; 230 s for one small TCXO transceiver, [TAPR DCC 2022][dcc2022]), and tens of minutes (enclosure soak).

**Outdoors, sun, cloud and shade (rows 36–42).** The LNB of row 36 leads air temperature by about 50 minutes and lags insolation by about 30; its housing runs about 17 °C above air at 800 W/m²; regression on air temperature alone gives an apparent 0.27 ppm/°C. Operators of at least eight further unmodified PLL LNBs report retuning roughly every 10 seconds (four units), contacts lost when sun and cloud alternate, and wind, rain and sunrise as the bad moments ([A], [AMSAT-DL forum][amsat-captures], [usable-LNB thread][amsat-usable], [software-correction thread][amsat-software], [Wolters][wolters], [G4ELI][g4eli]). The trace review reads that as a few hertz per second at 10 GHz, a few tenths of a ppb/s. An older non-PLL LNBF (a few selected units of 27) showed a spectral width of about 100 Hz over 30 s, about half of it thermal; the trace review converts that to 0.17 ppb/s [review-derived, oscillator assumed at 9.75 GHz] ([C], [Haystack memo][haystack]). **No class (a) clock was measured in a vehicle, and nothing under deliberate shade; the CB vehicle figures (Table 4, rows 4 and 7) are anecdotal or [A/C] only.** Every vehicle figure is a slope multiplied by a ramp; the ramps are in the [environments note][note20].

**Thermal shock (rows 43–45).** Two dongles give 30-minute secants. The hair-dryer test measured temperature and time error, not frequency slew, and its authors regard such heating as unlikely in service. One MEMS oscillator, a different technology, moved about 1 kHz at 144.42 MHz (6.9 ppm) in roughly a second under a freeze spray, judged by ear ([A], [NZ0I][nz0i]).

**Humidity.** Nothing was found for either class.

### Slopes measured in place

Slew is slope times temperature rate. Table 2 collects the slope half.

**Table 2. Temperature coefficients of devices in this note.** Sensor temperatures are not crystal temperatures.

| Device (units) | ppm/°C | Against | Class, source |
|---|---|---|---|
| Raspberry Pi 3 (1) | 0.039 near 67 °C; ±0.06 either side of a zero at 47 °C; 0.256 in room air | CPU-zone sensor | [C] [NTPsec][ntpsec-heat], [zero-TC post][ntpsec-zero], [More Heat][ntpsec-more] |
| Raspberry Pi 3B (1) | about 0.3 | Room air | [C] [Pivarnik 2025][pivarnik] |
| Arduino, 16 MHz crystal (1) | +0.06 | Chip sensor | [C] [jorisvr.nl][jorisvr] |
| Mica2 node, 7.37 MHz crystal (2) | −0.11; −0.16 (each ±50 %) | Chamber, 0 to 20 °C | [P, thesis] [Sommer 2011][sommer] |
| Outdoor Ku LNB (1) | −0.14 fitted (−0.13 to −0.15) | Modelled housing temperature | [C, preprint] [Passmore 2026][passmore] |
| ESP32-C3 boards (3) | 0.16–0.23 | Chip sensor | [preprint] [Albousayri and Hamdaoui 2026][albousayri] |
| Galaxy CB radios in a vehicle (2) | 0.165 | Cabin, daily cycle | [A/C] [WorldwideDX][wwdx-galaxy2] |
| PCs under load (3) | 0.21–0.33 (two); 0.64 (one); sign reversed on one machine | CPU temperature | [P] [Murdoch 2006][murdoch] |
| One PC, project's on-file study | 0.277 | Sensor near the oscillator | [C], not re-opened; cited in the [PC review][rev-pc] |
| Moto G6 phone (1) | 0.28–0.29 | Phone sensor | [P, conference] [Givehchian et al. 2022][givehchian] |
| Canned 25 MHz oscillators (32) | −0.2 to −0.3 from 25 to 40 °C; zero near 0–10 and 55–65 °C; +1.0 to +1.15 at −40 °C; +0.6 to +0.9 at 85 °C | Chamber, 2.5 °C steps (plot) | [P] [Haapala et al. 2020][haapala] |
| GNSS-module crystals (13) | −0.25 to −0.30 mean from 0 to 60 °C; 0.50–0.67 from −40 to −10 °C; 0.33–0.53 from 70 to 85 °C | Maker's plot | [M] [u-blox][ublox] |
| SDR-1000, 200 MHz oscillator (1) | −0.34 | Enclosure | [C] [febo.com][febo-sdr1k] |
| Pentium II (1) | −0.43 | CPU, fan disconnected | [P] [Marouani and Dagenais 2008][marouani] |
| Bearcat 980 SSB CB radio (1) | +0.05 to −0.68 between soaked points (Table 3) | Chamber | [S] [Timco report][timco] |
| 32 MHz crystal, patent statement | under 5 ppm over 0 to +40 °C; about 0.5 outside | — | [M-pat] [US 10,944,359][us10944359] |
| Rule of thumb | about 1 | — | [P] [Mills and Kamp][mills-nano]; [C] [NTP FAQ][ntpfaq] |

Units of one model differ: the Graham authors found clearly different curves between same-model boards, and a seven-month retest moved one curve by about 1 ppm ([Najafi and Wei 2022][graham]).

## CB SSB radios and Si4732 receivers: one table, forum reports and analogues

**No frequency-against-time measurement of a CB SSB radio or of an ATS-20, ATS-25, ATS Mini or any other Si4732/Si4735 receiver was found in three rounds of searching.** The SSB review found none before its search allowance ran out. The trace review ran about 50 searches, opened about 15 more forum threads and confirmed the absence. The recent-literature review found no source specific to the class. The trace review's verdict is that no rate in this class meets the [C] standard. What exists is one regulatory table, practitioner reports without time axes, and traces from other plain-crystal equipment.

### The one type-approval table

One Uniden Bearcat 980 SSB (AM 4 W, SSB 12 W PEP) was soaked for an hour at each temperature and keyed for one minute; the worst of four readings at 15 s intervals was reported. The counter's reference is not stated in the extract ([S], [Timco report 26AUT12][timco]).

**Table 3. Bearcat 980 SSB: offset from 27.185023 MHz and slope to the next point** [slopes review-derived].

| °C | −30 | −20 | −10 | 0 | +10 | +20 | +30 | +40 | +50 |
|---|---|---|---|---|---|---|---|---|---|
| ppm | +19.09 | +19.61 | +17.76 | +15.88 | +9.78 | +3.11 | −3.65 | −9.49 | −12.53 |
| ppm/°C | +0.052 | −0.185 | −0.188 | −0.610 | −0.667 | −0.676 | −0.584 | −0.304 | |

- The span is 32.14 ppm over 80 °C. The slope is steepest across ordinary room and cabin temperatures, −18.4 Hz/°C at 27.185 MHz.
- Supply: −0.07 ppm at −15 % of 13.8 V and −0.18 ppm at +15 %, about 0.087 ppm/V and at most 4.9 Hz [review-derived].
- The table holds soaked points. It carries no transient, no lag and nothing about the minute of key-down, and it is one unit.
- **Model values on the steepest slope** [review-derived, D]: 1.13, 5.6, 11.3, 22.5 and 56 ppb/s for crystal ramps of 0.1, 0.5, 1, 2 and 5 °C/min (0.031 to 1.53 Hz/s at 27.185 MHz). Moving the soaked radio from 0 to +30 °C changes it by 19.5 ppm, about 531 Hz; warmed through in 10, 20 or 30 minutes that is 33, 16 or 11 ppb/s. The warm-through time has no source.
- The SSB review infers that a slope this steep and this uniform reflects oscillator circuits as much as any one crystal. Forum posts describe a 10.240 MHz PLL reference, separate offset and carrier crystals and a varactor-pulled clarifier ([A], [WorldwideDX][wwdx-ssb], [Cobra 148 thread][wwdx-148], [Galaxy thread][wwdx-galaxy]); one tuning diode measured +442 ppm/°C in capacitance ([C], [Hayward 1993][hayward]). The Bearcat's own architecture was not found.

### What practitioners report

**Table 4. CB SSB reports.** Fractions are at 27.185 MHz [review-derived]. None has a time axis except row 6.

| # | Report | Units | How measured | Fraction | Class, source |
|---|---|---|---|---|---|
| 1 | Most SSB CBs drift 300–400 Hz cold to warm; 1 kHz "isn't uncommon" with a clarifier modified for wider swing | One operator's experience | Not stated | 11.0–14.7 ppm; 36.8 ppm | [A] [Copper Talk, Aug 2006][ct-2006a] |
| 2 | A new Cobra 148 NW ST up to 300 Hz off "hot and cold"; an older Uniden Grant none | 1 each | Not stated | 11.0 ppm | [A] [same thread][ct-2006a] |
| 3 | Smallest drift seen about 30 Hz (a Uniden chassis); typical about ten times that | One operator | Not stated | 1.10 ppm | [A] [Copper Talk, Oct 2006][ct-2006b] |
| 4 | Modified Grant XL in a vehicle: about 100 Hz up and down under extreme cabin swings; steady when the temperature is | 1 | Counter | 3.68 ppm | [A] [same thread][ct-2006b] |
| 5 | Most drifted at least 100 Hz and some over 300 Hz; Uniden boards 150 Hz or less; the best (a Stalker XX) 50 Hz from stone cold | More than 50 radios in about a month | On air against a warmed TS-450 zero-beat to WWV | 3.68, 11.0, 5.52, 1.84 ppm | [A, stated reference] [Copper Talk, Feb 2005][ct-2005] |
| 6 | Ranger RCI-6300F150 reads 27.1653 MHz cold and 27.1647 MHz after 15–20 min | 1 | Its own display, 100 Hz resolution | −22.1 ppm; **−24.5 to −18.4 ppb/s** | [A] [WorldwideDX, 2021][wwdx-rci] |
| 7 | Two Galaxy radios, a year in a car: 50 Hz over a 20 °F range in 24 h | 2 | Instrument not named, notes lost | 1.84 ppm; 0.043 ppb/s as a 12 h secant | [A/C] [WorldwideDX, 2011][wwdx-galaxy2] |
| 8 | Galaxy DX99V in daily vehicle use drifts for its first 15 min and is "unusable until it warms up" at 40 °F; the owner's three other radios did not | 1 | None | Not quantified | [A] [WorldwideDX][wwdx-ssb] |
| 9 | An SS-158EDX drifts in winter unless the heater runs; Galaxy radios drift by hundreds of hertz, with sudden temperature change a trigger | 1; several | None | Not quantified | [A] [WorldwideDX][wwdx-ss158], [WorldwideDX][wwdx-galaxy-p2] |

- **Row 6 is the only time-bounded CB figure.** It is 600 ± 100 Hz on a display that shares the warming chassis. An exponential with a 5–7.5 minute time constant would start at 49–74 ppb/s [review-derived, shape assumed].
- Spread over an assumed 15–30 minutes, 300–400 Hz is 6–16 ppb/s [review-derived]. On the Bearcat slope it corresponds to a 16–22 °C rise at the oscillator, a plausible internal warm-up.
- **No key-down drift figure exists.** An SSB set holds no carrier without a tone, and nobody reported a tone test.
- Technicians warn that the aftermarket counter is often what drifts ([A], [WorldwideDX][wwdx-magnum]) and that a probe shifts the reading. A tuning guide asks for 45–60 minutes of warm-up before alignment ([A], [Copper Talk][ct-guide]). The 1 kHz complaint that opened row 1's thread was traced to poor grounding.

### Analogues with a trace

**Table 5. Class (b) analogues.** One unit each.

| # | Condition | Device; reference | Observation; window | ppb/s | Basis | Class, source |
|---|---|---|---|---|---|---|
| 1 | Settled | Tecsun PL-880 receiver; CHU 7850 kHz tone, 1-min FFT, 1 Hz steps | ±1 Hz for about an hour after an hour on (±0.13 ppm); then +23 Hz over 7 h (2.9 ppm), ambient unmeasured | unresolved; 0.12 | M bound; M secant | [C] [SWLing Post][pl880] |
| 2 | Settled, furnace start | SDR-1000, plain 200 MHz oscillator; rubidium-referenced counter, 5 s sampling | Sharp 15 Hz excursions at 50 MHz (0.3 ppm), one unexplained, one when the furnace came on; durations not given | 1.0 if 300 s; 5.0 if 60 s | M excursion; D rate | [C] [febo.com][febo-sdr1k] |
| 3 | Settled, specification | Non-TCXO amateur transceivers | ±1 ppm per hour at 25 °C after the first hour | 0.28 | X | [M] [IC-706MKIIG][ic706], [IC-7400][ic7400]; transcribed: [FT-817][ft817], [FT-857D][ft857d], [FT-450D][ft450d] |
| 4 | Warm-up | QDX rev 1, plain 25 MHz crystal; a second receiver of unstated reference | 30 Hz down at 14 MHz in 12 min (2.1 ppm) | 3.0 | M secant | [M] [QDX manual][qdx-manual] |
| 5 | 5 W FT8 at a little under 50 % duty | Same | A further ≈60 Hz in 35 min (4.3 ppm); ≈90 Hz in 47 min in all | 2.0; 2.3 overall | M secant | [M] [QDX manual][qdx-manual] |
| 6 | Warm-up | PL-880 | 1046 → 1012 Hz in about 30 min at 7.85 MHz (4.3 ppm) | 2.4 | M secant | [C] [SWLing Post][pl880] |
| 7 | Warm-up | SDR-1000 | 1600 → 750 Hz high at 50 MHz in 50 min (17 ppm), most of it in the first 30 | 5.7 | M secant | [C] [febo.com][febo-sdr1k] |
| 8 | Warm-up, specification | Non-TCXO amateur transceivers | ±7 ppm from 1 to 60 min; ±4 ppm in the first 60 min | 2.0; 1.1 as one-sided averages | X | [M] as row 3 |
| 9 | WSPR transmission | Ultimate3S, Si5351A with plain 27 MHz crystal | "may be 4 Hz" in a 110.6 s frame on 10 m (0.14 ppm) | 1.3 | X: maker's statement, no trace | [M] [QRP Labs AN001][an001] |
| 10 | WSPR transmission | Kenwood TS-480SAT without TCXO | ±4 Hz on 10 m | ±1.3 | A commenter's report | [A] [EI7GL][ei7gl] |
| 11 | WSPR transmission | Unknown 28 MHz transmitter; one receiver's waterfall | About 15 Hz in the 2-min slot (0.53 ppm) | 4.4 | M secant | [A] [EI7GL][ei7gl] |
| 12 | Warm-up, wider class | Home-built LC oscillator (no crystal); counter | 150 Hz in the first 10 min (21 ppm at an assumed 7 MHz) | 36 | M secant | [C] [Hayward 1993][hayward] |
| 13 | Specification read as a rate | Yaesu FT-7B | Under 300 Hz from cold; under 100 Hz after 30 min | 5.8; 1.9 at 28.5 MHz | X; 30-min windows assumed | [M, via Wikipedia] [FT-7B][ft7] |
| 14 | After transmitting (a TCXO radio; kept for its time constant) | QDX with TCXO; GPSDO | 0.75 Hz receive shift after two FST4W-300 transmissions, returning with a time constant of about 230 s | 0.23–0.24 initial | D from the stated time constant | [C, conference] [TAPR DCC 2022][dcc2022] |

Uncompensated LC oscillators measured −28 ppm/°C, or 47 ppb/s at only 0.1 °C/min ([Hayward 1993][hayward]). Makers and users of plain-crystal Si5351 kits name the same causes: the amplifier heating the crystal, supply sag at key-down and the synthesiser chip's own die temperature ([QRP Labs AN001][an001]; [A] [uSDX beacon notes][usdx-beacon]). A magazine table lists ±1 to ±4 Hz of first-hour drift for four 1990s synthesised transceivers, a different class ([QST, Oct 2002][qst2002]).

### What this evidence is worth

- **The type-approval table** gives a credible static slope for one radio and nothing about rate or spread. A second table could not be read: the FCC report sites refused automated access in both rounds.
- **The forum reports** agree with each other across three threads and two forums on the size of cold-to-warm movement (100–400 Hz), and that size fits the Bearcat slope. Their references are a zero-beat HF rig, on-air reports or the radio's own counter. They bound an excursion and say almost nothing about rate.
- **The two slopes disagree by a factor of 4.1**: 0.676 ppm/°C from a chamber soak of one radio and 0.165 ppm/°C from the daily cabin cycle of two others.
- **The analogues** have one reference and a different layout from a CB set with two or three crystals and a varactor clarifier. They set the order of magnitude over 10–50 minutes and leave the first minute open.
- Whether current CB and export radios use a single TCXO or DDS reference, which would move them out of this class, is unverified.

### Si4732 receivers

The delivered frequency of an Si4732 receiver is not a fixed multiple of its crystal, so reference drift is only one term and probably not the largest.

- **Reference.** The datasheet takes 32.768 kHz as typical, allows ±100 ppm, requires ±50 ppm for short-wave seek and tune, and warns that bus activity during tuning can disturb the crystal oscillator ([M], [Si4735-D60 datasheet][si4735-ds]). The crystal fitted to any ATS receiver was not identified. A comparable part is in [the tuning-fork section](#non-at-time-bases-under-the-same-label).
- **Not phase-locked.** A 2026 patch author states that the chip's clock is an internal oscillator that is constantly corrected, that its smallest adjustment is "around 20-30ppm", and that SSB uses a separate fast loop acting on the beat-frequency offset ([C/A], [ATS Mini discussion 377][ats377]). A tester who first suspected the crystal concluded otherwise: the error varies by several hundred hertz with the set frequency, and an external reference clock gives the same behaviour ([C/A], [discussion 73][ats73]).
- **Measured static error.** About ±200 Hz across 1 kHz tuning steps with an external 32.768 kHz clock (±7.1 ppm at 28 MHz); per-band corrections from about −400 to +250 Hz over 1–29 MHz, different for the two sidebands; "within about 350 Hz at any frequency" ([C], one set-up and one unit, [ats-mini pull request 197][pr197]). One ATS-20+ receives 10000.00 kHz at 9999.77–9999.78 kHz, −22 to −23 ppm ([C], [issue 44][ats20-issue44]). The firmware's ±2000 Hz calibration (±66.7 ppm at 30 MHz) "is not always enough on the higher HF bands" ([discussion 73][ats73]; [M] [ATS Mini manual][atsmini-manual]).
- **Drift against time.** Not measured. One builder calls long-term stability "surprisingly solid", without numbers ([C/A], [Neufeld][neufeld]). One search summary claimed drift as the battery runs down; the page could not be opened.
- **Self-heating.** The ATS Mini draws about 100 mA with the display on, 170 mA with Wi-Fi and 40–70 mA in its sleep modes ([ATS Mini manual][atsmini-manual]). No temperature or frequency effect of these changes, or of charging, has been measured.

## Rate grows as the window shrinks

Every source shows a larger rate over a shorter window, and no input resolves either class below about ten seconds.

**Table 6. Largest measured rate against window.**

| Window | ppb/s | Unit | Where |
|---|---|---|---|
| 1–24 h | 0.012–0.14 | Servers | Table 1, rows 2, 5 |
| 7 h | 0.12 | Portable receiver, settled | Table 5, row 1 |
| 30–50 min | 0.83 (fan); 5.7 (warm-up); 7.8 (from a freezer) | Laptop; SDR-1000; dongle | Table 1, rows 12, 43; Table 5, row 7 |
| 12–20 min | 3.0 (warm-up); 18–25 [A] | QDX rev 1; one CB radio's own display | Table 5, row 4; Table 4, row 6 |
| 5 min | 13.3; 14–19 | Dongle; three boards | Table 1, rows 21, 23 |
| 110.6 s | 1.3 stated; census up to its search limit | Plain-crystal kit; WSPR population | Table 5, row 9; census |
| 60 s | 1.16; 4.3 | Transceiver after its fan stops; Pluto one minute after key-up | Table 1, rows 13, 31 |
| 15–20 s | ±1.1; 2.5 | Transceiver at fan transitions; oscillator at power-on | Table 1, rows 14, 25 |
| 10 s | 11.25; ≥37 | Pluto after key-up; oscillator powered on at the cold extreme | Table 1, rows 31, 26 |
| 2 s | 22–87 | Sub-GHz module beside its amplifier (analogue) | Table 1, row 33 |
| about 1 s | about 125–150 | Patent figures, not measurements | Table 1, row 34 |

- **Shortest resolved window, class (a):** 10 s, from one rate plot and one oscillator study whose first seconds are off scale. The 2 s figures come from a different class of radio. For PC and server clocks nothing with an adequate reference is shorter than about 5 minutes: a 1 s gate with 1 µs of timestamp noise resolves only 1 ppm, and one apparent 10 ppm change in a second was traced to interrupt wake-up latency ([Najafi and Wei 2022][graham]).
- **Class (b):** no resolved window for a CB or Si4732 receiver. The type-approval procedure takes four readings in a minute and keeps the worst.
- **A smooth thermal response sets a ceiling at a given window.** For a first-order response of time constant τ, the rate over a window W is the peak rate times (τ/W)(1 − e^(−W/τ)). With τ of 5 minutes that factor is 0.98 at 10 s, 0.91 at 1 min, 0.63 at 5 min and 0.17 at 30 min [review-derived, [PC review][rev-pc]]. On that model a five-minute secant understates the peak by 1.2–2.7 times for τ of 15–2 minutes.
- **The two short traces do not follow one time constant.** The Pluto's first 30 s are faster than the roughly 200 s exponential that fits its tail. The canned oscillator loses about three quarters of its change in under 10 s, then shows apparent time constants of 22, 36 and 58 s [review-derived, plot]. The Pluto's rate at 10 s is 5.0 times its mean over seven minutes [derived: 950 ppb ÷ 420 s = 2.26 ppb/s; 11.25 ÷ 2.26]. Its mean over the first minute is 6.1 ppb/s [derived: 367 ÷ 60].
- The SSB review concludes that one slew number per condition is incomplete and that an excursion-against-window envelope would represent the evidence better.

## Steps and jumps, kept apart from slews

Step-like events are documented in both classes. None has statistics of size or frequency of occurrence.

**Table 7. Steps recorded.**

| Event | Size | Device (units) | Class, source |
|---|---|---|---|
| Retune away and back at 25.1 MHz | Required correction −220 → +120 Hz: 340 Hz, 13.5 ppm | Si4732 receiver (1), signal generator | [C] [pull request 197][pr197] |
| Tuning in 1 kHz steps | Error "not constant", about ±200 Hz | Si4732 with an external clock (1 set-up) | [C] [pull request 197][pr197], [discussion 377][ats377] |
| Synthesiser retuned every 16 kHz, fine offset covering the gap | "Rough switching"; size unmeasured | ATS-20 firmware | [C/A] [ats20_ats_ex][ats20fw] |
| Antenna touched near its base | Audible pitch shift as the 3–3.4 GHz oscillator is pulled and corrected; same with an external clock | 3 ATS receivers; 1 MiniRx | [C/A] [discussion 73][ats73], [Neufeld][neufeld] |
| Band edge to band edge on 40 m; bandwidth change | Setting needed moves +25/−50 Hz; 25–50 Hz | ATS-25 (1), by ear | [A] [N9EWO][n9ewo-ats25] |
| Experimental patch with automatic frequency control on | "the SSB tone drifts" | ATS Mini | [C/A] [discussion 377][ats377] |
| CB mode change | Carrier crystal switched or shifted by design; unmeasured | Forum descriptions | [A] [WorldwideDX][wwdx-148] |
| Supply 12.0 → 14.4 V | About 0.2 ppm, 6 Hz at 27 MHz [review-derived from 0.087 ppm/V] | Bearcat 980 SSB (1) | [S] [Timco report][timco] |
| Furnace start, and once unexplained | Sharp 15 Hz at 50 MHz, 0.3 ppm; duration not given | SDR-1000 (1) | [C] [febo.com][febo-sdr1k] |
| Fan start during key-down | −0.6 → +1.7 Hz at 1241.1 MHz, 1.9 ppb | IC-9700 (1) | [L] [AB4OJ][ab4oj-9700] |
| Unterminated reference cable connected | 400–500 Hz at 144 MHz, 3.1 ppm | IC-746PRO (1) | [C] [ON7EQ][on7eq] |
| 33 mA output load switched | −0.1 ppm (crystal board); −4.8 ppm (ceramic board) | Arduino (1 each) | [C] [jorisvr.nl][jorisvr] |
| Laptop switched to battery | Brief offset jump with skew unchanged (Linux); skew itself changed (Windows XP); no magnitudes | One laptop | [P] [Kohno et al. 2005][kohno] |
| Laptop fan starts | A visible bend; a "jumpy" history marks a crystal near a heat source | One laptop | [C] [DL4YHF][dl4yhf] |
| Sudden drop after an initial rise | Up to almost 3 min after start-up at −15 to −35 °C; size not given | 8 of 16 oscillators of one make (plot) | [P] [Haapala et al. 2020][haapala] |
| Activity dip (a narrow anomaly at one temperature) | About 3 ppm in the paper's table; 2–20 ppm quoted from older work | 3, possibly 4, of 32 oscillators | [P] [Haapala et al. 2020][haapala] |
| Micro-jump | Typically 10 ppb, peaks to 300 ppb (secondary); 1–100 ppb, screened at 33 ppb (patent) | Quartz oscillators generally | [P, secondary] [Haapala et al. 2020][haapala]; [M-pat] [US 9,476,989][us9476989] |
| Heating against cooling branch | Up to 150–170 ppb on a first 50–65 °C cycle; ±25 ppb for the other make | 32 oscillators | [P] [Haapala et al. 2020][haapala] |
| Offset jumps between captures | 10–20 kHz at 5.825 GHz, 1.7–3.4 ppm; no time base | One Wi-Fi device of 10 recorded | [preprint] [Xie, Peng and Zhang][xie] |

- **Not oscillator steps.** Hourly cron jobs put spikes in one Pi's frequency log ([NTPsec][ntpsec-heat]). Processor counters have documented discontinuities from frequency scaling, deep idle and system-management interrupts ([M], [Linux kernel][kernel]). Phones carry a counter for hardware-clock discontinuities ([M], [Android GnssClock][gnssclock]). The recent-literature review reads the Wi-Fi jumps as retuning or estimator error as readily as temperature.
- **Steps by design.** One beacon kit applies its GPS correction only between transmissions ([QRP Labs AN001][an001]). A GPS-aided KiwiSDR corrects every few seconds and shows a one-second scatter of 0.046 Hz at 10 MHz, 4.6 ppb; that is a deviation, not a step size ([TAPR DCC 2022][dcc2022], [Klofas][klofas-kiwi]).
- **Reclassified by the trace review.** The first-round anecdote of a "TCXO chirp" in the first 10–20 s of transmit on the IC-746 and IC-910 ([A], [N6GN][n6gn]) is carried there at about 7–21 ppb/s. The IC-746PRO and IC-7400 standard reference is a ±7 ppm crystal oscillator, so the trace review files the anecdote with free-running crystals unless the optional unit was fitted. The IC-9700 is ±0.5 ppm by specification, yet its master oscillator is an uncompensated VCXO corrected by firmware; its 83 ppb unsynchronised offset and ±1 ppb/s fan transients are evidence about a plain oscillator near a fan.
- Whether an Si4732 step can occur without retuning is not documented. Nothing was measured during PLL relock, band change or clarifier movement. TCXO compensation steps belong to the [TCXO note][note31].

## What the WSPR census shows and cannot show

The census is the only evidence here that samples thousands of stations. It shows that transmitting moves frequency far more often than receiving and that drifting is concentrated in a minority of stations. It cannot supply a worst case or a figure for either class.

**What the number is.** Read from the decoder source, the drift value is a linear frequency change fitted across the 110.592 s signal, searched over −4 to +4 Hz and printed after truncation toward zero ([wsprd.c][wsprd]). One unit is 9.04 mHz/s. A reported magnitude of at least *k* means a true change of roughly *k* − 0.25 Hz or more. The census covered one week in each season of 2026, fourteen bands and 176 million spots ([README][census], [results][census-results]). It separates the two ends by medians: across at least five receivers for one transmission (transmitter side), and across at least five transmitters in one receive interval (receiver side).

**Table 8. Share of events with nonzero drift, four weeks pooled.** Thresholds are referred to the carrier.

| Band | Nonzero threshold, ppb/s | Transmitter side | Receiver side | Transmitter side at the top bin (≥4) | Search limit, ppb/s |
|---|---|---|---|---|---|
| 3.5 MHz | 1.9 | 1.69 % of 367,278 | 0.066 % of 1,163,315 | 0.216 % ≥ 9.5 ppb/s | 11.4 |
| 7 MHz | 0.96 | 4.08 % of 1,213,286 | 0.309 % of 4,382,637 | 0.114 % ≥ 4.8 | 5.78 |
| 10 MHz | 0.67 | 8.18 % of 773,578 | 0.567 % of 2,361,400 | 0.877 % ≥ 3.3 | 4.01 |
| 14 MHz | 0.48 | 9.33 % of 1,442,036 | 1.18 % of 3,641,347 | 0.677 % ≥ 2.4 | 2.89 |
| 21 MHz | 0.32 | 11.56 % of 327,022 | 1.60 % of 560,410 | 0.554 % ≥ 1.6 | 1.93 |
| 28 MHz | 0.24 | 15.35 % of 224,473 | 2.62 % of 238,388 | 0.895 % ≥ 1.2 | 1.45 |

- **Transmitter against receiver.** From 1.8 to 28 MHz a transmission shows nonzero drift five to twenty-five times as often as a receive interval (5.9 times on 28 MHz, 7.9 on 14 MHz, 26 on 3.5 MHz). Transmitter-side drift is mostly downward on 7–18 MHz and 28 MHz (7.1 % negative against 2.2 % positive on 14 MHz). Heating after key-down would give a consistent sign; the census has no temperature data and does not prove that cause.
- **Concentration by station.** On 14 MHz, 58.9 % of 4,019 transmitter station-weeks never showed a nonzero median, 20.7 % showed one in at least a tenth of their transmissions, 9.6 % in at least half and 4.8 % in at least nine tenths; 6.5 % reached the top bin at least once. On 28 MHz the same shares are 55.0, 26.7, 13.7 and 7.3 %. Among 4,038 receiver station-weeks on 14 MHz, 47.3 % were never nonzero, 5.3 % were nonzero in at least a tenth of their intervals and 2.8 % reached the top bin at least once.
- **Receivers.** On 14 MHz, 98.8 % of receive intervals were below 0.48 ppb/s; 0.17 % reached 1.1 ppb/s, 0.042 % reached 1.8 and 0.013 % reached 2.4.
- **Several ppb/s occurs while transmitting.** On 3.5 MHz, 0.55 % of transmissions changed at 4.4 ppb/s or more and 0.22 % at 9.5 ppb/s or more.
- **Band dependence.** The nonzero share rises with band. The trace review offers a mechanism: a fixed fractional self-heating drift gives more hertz on a higher carrier and so crosses an integer threshold more often. The shares do not fall on one curve of fractional rate: near 1 ppb/s the transmitter-side share is 4.1 % from 7 MHz, 3.3 % from 14 MHz, 1.6 % from 21 MHz and 0.9 % from 28 MHz.
- **Season.** Receiver-side drift on 14 MHz was 1.69 % in the January week against 0.96 % in July and 1.08 % in October. One week per season cannot establish a seasonal effect.

**What it cannot show.**

- **A worst case.** Anything faster than the search limit is undecoded or misreported, so the top-bin shares are lower bounds. On 14 MHz and above the decoder cannot see several ppb/s at all.
- **Anything shorter than 110.6 s.** A change that happens in ten seconds and then stops is reported as a much smaller slope, or as zero.
- **Either class.** Transmitters mix GPS-disciplined beacons, TCXO transceivers and plain-crystal kits; receivers mix GPS-corrected SDRs, TCXO radios and plain crystals. No row can be assigned to a reference class.
- **The reference oscillator**, unless the whole carrier comes from one reference. A station on 475 kHz through a transverter shows its 28 MHz stage's hertz, about sixty times its oscillator's fractional rate.
- **Rates below the threshold.** "Zero" on 14 MHz means anything under about 0.48 ppb/s.
- **Stations that drift too much to decode, or whose operators fixed the drift.** The population is biased toward working equipment, and the five-peer rule favours strong transmitters.
- **Other duty patterns.** WSPR transmits for 110.6 s and rests for several times that.
- **Uncertainty.** Individual stations were not examined, nothing was compared against known hardware, and no interval allows for clustering by station. In the October week on 14 MHz roughly a third of the spots came from each of three software families, and each family reported nonzero drift for 10–19 % of its spots; only one decoder's source was read. Ambiguous medians (0–1.5 % of events) are left out of the shares.

Unit-level reports fit inside the census. A TCXO transceiver reports −1 Hz on a first transmission and zero on the next ([C], [G0MJI][g0mji]). The maker of a plain-crystal kit expects up to 4 Hz on 10 m without mitigation, which is at the decoder's limit ([QRP Labs AN001][an001]).

## Static offsets: where ±100, ±200 and ±20 ppm hold

For crystal-referenced system and RF clocks ±200 ppm holds in every referenced measurement and ±100 ppm in all but one. For audio sample clocks neither holds. For CB SSB sets ±20 ppm is not established.

**Table 9. Offset surveys.**

| Population | Reference | Count | Result | Class, source |
|---|---|---|---|---|
| Internet hosts on NTP, 1990s | NTP | About 20,000 | Median 78 ppm; some to 500 ppm. An operating-system rate that includes tick calibration | [P] [Mills, PTTI 1996][mills-ptti] |
| Datacentre network-card clocks | Each other | 237 servers (4740 pairs); 128 servers (1280 pairs) | Pairwise SD 4.5 ppm, maximum 32.1; SD 5.7, maximum 16.5 | [P] [Huygens 2018][huygens] |
| PC motherboards, three same-model groups | GPS PPS | 5, 8, 7 | Spread 30.7, 28.7, 21.9 ppm peak to peak; absolute offset not readable | [P] [Marouani and Dagenais 2008][marouani] |
| Servers | Caesium | Count not given | Order of 10 ppm; test system 36.9 ppm | [P] [Levine 2020][levine] |
| PCs and one laptop | Remote estimate | A few | −58.2 to −57.6 ppm on nine occasions over three months; about 68, 80 and 175 ppm on other machines | [P] [Kohno et al. 2005][kohno] |
| PCs | An unreferenced PC | 4 | 4.4, 95, 125 and 180 ppm relative | [P] [Murdoch 2006][murdoch] |
| Raspberry Pi 3; one PC | GPS PPS; reference pulse | 1; 1 | −4.4 to −2.5 ppm; 13.9 ppm | [C] [NTPsec][ntpsec-heat], [NTP FAQ][ntpfaq] |
| Arduino, 16 MHz crystal | GPS PPS | 1 | **+105 ppm** | [C] [jorisvr.nl][jorisvr] |
| Consumer audio paths, devices of about 2010–2015 | GPS PPS | 21 rows, 20 models | Median magnitude 13.7 ppm. Outside ±20 ppm: 8 (38 %). Outside ±50: 6 (29 %). Outside ±100: 3 (14 %). **Outside ±200: 3 (14 %)**, at +416.84, +416.76 and +273.93 ppm | [C] [protyposis.net][protyposis] |
| Same page, video path | GPS PPS | 1 tablet | −554.19 ppm, against +13.39 ppm for its audio | [C] [protyposis.net][protyposis] |
| Recent phones and Raspberry Pi sound cards | A studio interface of unknown offset | 5; 3 | −1.44 to +16.62 ppm; −10.35, −23.18 and about −9 ppm | [P, preprint] [LibriWASN 2023][libriwasn] |
| RTL-SDR without TCXO | LTE; broadcast; GSM; a TCXO transmitter | 1; 2; 1; 1 | 50–70; 60 and 44; −9; 36–40 ppm | [P, workshop] [LTESS-track][ltess]; [C] [rtl-sdr.com][rtlsdr-tag], [Kalberla 2015][kalberla]; [A] [SatNOGS forum][satnogs] |
| ADALM-Pluto | Signal generator at 1358 MHz | 1 | 12.3 ppm mean; maker's tolerance ±25 ppm | [P] [Bednarz et al. 2024][bednarz]; [M] [Analog Devices wiki][pluto-wiki] |
| LoRa shields; ESP32-C3 boards | USRP receivers | 10; 3 | −4.3 to +5.1 kHz at 868.1 MHz; −91 to −106 kHz at 2.44 GHz | [preprint] [Shen et al.][shen], [Albousayri and Hamdaoui 2026][albousayri] |
| Bearcat 980 SSB | Counter | 1 | −12.53 to +19.61 ppm over −30 to +50 °C | [S] [Timco report][timco] |
| Galaxy DX99V PLL reference | Unspecified counter | 1 | +31 ppm after more than an hour of warm-up | [A] [WorldwideDX][wwdx-ssb] |
| Galaxy radios as delivered | Not stated | "have been seen" | 1700 Hz, 62.5 ppm | [A/C] [WorldwideDX][wwdx-galaxy2] |
| ATS-20+ | A 10 MHz signal | 1 | −22 to −23 ppm | [C] [issue 44][ats20-issue44] |

In ppm the LoRa-shield and ESP32-C3 row is −5.0 to +5.9 and −37 to −43 [derived: 4.3 and 5.1 kHz ÷ 868.1 MHz; 91 and 106 kHz ÷ 2440 MHz].

- **PC, server and RF crystals.** Specification statements are ±100 ppm for production server oscillators with 200 ppm assumed for safety, and ±50 ppm tolerance plus ±20 ppm over temperature for PC crystals, with chipset guidance under 90 ppm in total ([P], [Sundial][sundial], [Najafi and Wei 2022][graham]). Every crystal-level measurement against a reference lies inside ±105 ppm. The values beyond ±100 ppm are one hobby board at +105 ppm, relative skews of 125 and 180 ppm between unreferenced PCs, one remotely estimated 175 ppm and the 500 ppm tail of 1990s operating systems.
- **Audio.** The bound fails for about one device model in seven in the only GPS-referenced survey. The identical +416.8 ppm on two Apple devices, and the gap between one tablet's audio and video paths, point to a clock-synthesis ratio or resampling offset, not crystal tolerance (PC review inference). ±500 to ±600 ppm would cover every value in that table. The often-cited "−500 to +400 ppm" for handhelds is a citation of this page, not a second source ([Gburrek et al. 2022][gburrek]). Whether current phones still show such offsets is unknown; five recent ones do not.
- **SDR dongles.** Five units lie within 70 ppm. "±18 ppm is not uncommon" is a slide remark ([A], [WA1CYB][wa1cyb]).
- **CB SSB.** The regulatory limits are 50 ppm in the United States, ±1359 Hz at 27.185 MHz ([S], [47 CFR §95.965][fcc]), and 0.6 kHz, about 22.1 ppm, in Europe under normal conditions and at −10 and +55 °C with extreme supply ([S], [ETSI EN 300 433][etsi433]). One maker's manual gives 0.005 % tolerance and 0.001 % stability, 272 Hz ([M], [Cobra 148 GTL manual][cobra-manual]). The SSB review takes the ETSI figure as the likely origin of the "±20 ppm" label. **The survey count is one unit**: it stays inside ±20 ppm by 0.39 ppm at −20 °C [derived: 20 − 19.61]. Outside that are one forum-measured reference crystal at +31 ppm, units "seen" at 62.5 ppm as delivered, warm-up excursions of 3.7–14.7 ppm that add to any setting error, and 22 ppm on one radio's display. The SSB review concludes that ±20 ppm is not a safe static bound across vehicle temperatures.
- **Si4732 receivers.** The reference may be ±100 ppm by the datasheet, one unit sits at −22 to −23 ppm, and synthesis error adds up to ±7 ppm at 28 MHz.
- **Non-TCXO amateur transceivers**, by specification: ±4 to ±7 ppm in the first hour, ±5 ppm over 0–50 °C, ±350 Hz over 0–50 °C for one model ([M], [IC-706MKIIG][ic706], [FT-817][ft817], [TS-590SG][ts590], [IC-718][ic718]).

## Non-AT time bases under the same label

A clock labelled only by tolerance may be a tuning fork or a ceramic resonator. Both are steeper than any AT crystal away from room temperature, and both sit inside devices of class (a) and (b).

**32.768 kHz tuning forks.** Frequency follows β(T − T₀)² about a turnover T₀ of 25 ± 5 °C, so the slope is 2β(T − T₀): near zero in a 20–30 °C room and growing linearly away from it. Tolerance is ±20 ppm at 25 °C for current parts, ±100 ppm as a class label, and ageing is ±3 ppm in the first year ([M], [Epson FC2012AN][epson]; [P, workshop] [Schmid et al. 2008][schmid]). The offset alone is −4 ppm at 10 °C from turnover and −36 ppm at 30 °C from it on the datasheet coefficient [review-derived].

**The coefficient is disputed.** The datasheet maximum is −0.04 ppm/°C² ([Epson][epson]; [P, workshop] [Elsts et al. 2016][elsts2016]). One study measured −0.034 ± 0.006 on a Citizen part in sensor nodes ([P], [Castillo-Secilla et al. 2013][castillo]). A later study measured about −0.02 on the Epson part whose datasheet says −0.04, with a curve that is not exactly a parabola ([P], [Elsts et al. 2018][elsts2018]). One preprint prints −0.44, which the PC review treats as a probable misprint ([Ardizzon et al.][ardizzon]).

**Table 10. Tuning-fork slope and resulting rate.** Slopes in ppm/°C; rates in ppb/s for a 1 °C/min ramp at the crystal. Values for −0.034 and −0.04 at 10, 20 and 40 °C, and for −0.04 at 30 °C, are [review-derived]; the rest are [derived: slope = 2β·ΔT; rate = slope × 1000 ÷ 60].

| Distance from turnover | Slope at −0.02 (measured) | Slope at −0.034 (measured) | Slope at −0.04 (datasheet) | Rate at 1 °C/min |
|---|---|---|---|---|
| 10 °C | 0.4 | 0.68 | 0.8 | 6.7; 11; 13 |
| 20 °C | 0.8 | 1.36 | 1.6 | 13; 23; 27 |
| 30 °C | 1.2 | 2.04 | 2.4 | 20; 34; 40 |
| 40 °C (a parked car at 65 °C) | 1.6 | 2.72 | 3.2 | 27; 45; 53 |

At 5 °C/min the two right-hand coefficients give 57–67, 113–133 and 227–267 ppb/s at 10, 20 and 40 °C [review-derived]. For the measured cloud event of more than 1.6 °C/min at 45 °C the three coefficients give 21, 36 and 43 ppb/s [21 and 43 review-derived; 36 derived: 1.36 × 1.6 × 1000 ÷ 60]. All of this is slope × ramp. No input measured a tuning-fork clock's frequency slew directly.

**One laptop, measured in this pass.** The real-time-clock crystal of a PC is a tuning fork, and it is independent of the megahertz crystal behind the system clock. Timed against each other in one laptop on one evening, the two moved apart at **tens of ppb/s over 30–300 s windows during ordinary use**. The run finished after this note was drafted: over three hours the largest rates were 66, 48 and 26 ppb/s over 60, 100 and 300 s windows and 139 ppb/s over 30 s, with the processor sensor between 36 and 86 °C ([run summary][pair-results]; method and results in the [README][pair]). The expected cause is the tuning fork. Processor load drives the laptop's internal temperature far above the fork's turnover, where its slope grows by about 0.07 ppm/°C for every further degree, while an AT crystal has a few tenths of a ppm per degree. The sign seen, the real-time clock slowing as the machine warms, agrees with that. The limits are firm. The measurement is pairwise: neither crystal is a reference, so it shows that the two separated, not which one moved, and it cannot see movement they share. The temperatures logged are those of the processor, drive and controller, not of either crystal. A third clock from network time was too coarse to settle which crystal moved, and the planned load step was not run. It is one unit, one evening, indoors, on mains power, and it measures neither an audio sample clock nor a radio. Its bearing here is that megahertz system crystals under load change measured a few ppb/s or less (Table 1, rows 16–18), and that Si4732 receivers take their reference from the same kind of crystal.

**Ceramic resonators.** One Arduino Pro Mini measured −761 ppm against GPS, −8.7 ppm/°C, a range of 10.8 ppm over 18 hours and 286 ppm over several days with direct sunlight, and a −4.8 ppm step on switching a 33 mA load ([C], one board, [jorisvr.nl][jorisvr]). That slope gives 14.5 ppb/s at only 0.1 °C/min and 145 ppb/s at 1 °C/min [review-derived]. A second board was about −4000 ppm off, inside its ±0.5 % rating, with a temperature-related 14 ppm residual over 19 hours after trimming ([C/A], [softsolder][softsolder]). Both lie outside ±200 ppm.

## What each review concluded about the allowances

This note does not judge the planner's pairwise allowances. The reviews did, and their conclusions differ.

| Allowance, ppb/s pairwise | First-round class review | Trace review | Recent-literature review |
|---|---|---|---|
| Free-running 3.3, steady room | "Supported as conservative": 5–12 times above a pair of settled devices; not for a device still warming | "Contradicted for self-heating transmit starts, confirmed otherwise": one Pluto exceeds it for about 100 s after each key-up | "Supported with margin" for a 7 °C/h ramp or a warming module |
| Free-running 13, indoor HVAC | Conservative against every HVAC or airflow measurement found; not safe for a small exposed board in the modelled corner; equal to one dongle's cold-start secant | "Not contradicted; no direct measurement" | "Neither confirmed nor contradicted by measurement" |
| Free-running 67, rapid thermal change | Covers every measured value (5 times) and the modelled initial slopes (1.4 times); not shown to cover two opposed cold starts, a 5 °C/min ramp on a steep crystal, shock, ceramic resonators or tuning forks | "Not contradicted": the fastest traced unit is 0.17 of it | Supported without a keyed amplifier; "contradicted" in the first second beside one (patent figures); two cold power-ons at once give 74 |
| Cheap SSB 2.7, steady room | "Weakly supported, and only conditionally": matched by a single plain-crystal radio warming up or duty cycling | Consistent for a warmed radio; "contradicted for a cold start in a steady room" | No class-specific evidence |
| Cheap SSB 13, indoor HVAC | "No direct measurement"; 1.2–3 times above a derived opposed pair, none over warm-up | "Not contradicted; no direct measurement" | No class-specific evidence |
| Cheap SSB 27, rapid thermal change | "Plausible as a severe tier; not supported as a worst case" | "Unresolved, with one anecdotal indication against" | Used up by one end at 1.6 °C/min on a 1.0 ppm/°C slope |

## Single-unit rate by condition

Rates are in ppb/s for one unit. **Moderate** is what most measured units did in the condition. **Severe** is the largest value with a measured change and a measured window. **Worst case** is the largest value any input supports, including derived (D) and non-measurement (X) figures. The columns label how far the evidence is pushed, not probabilities. Row numbers refer to Table 1 unless a table is named.

**Table 11. Class (a): free-running crystals.**

| Condition | Moderate | Severe | Worst case |
|---|---|---|---|
| Settled, on for hours, indoors | 0.007–0.055. M and D over 1–24 h: two servers, one PC, two single-board computers, one SDR board after warm-up (rows 1–4, 6); one outdoor LNB fit with no stated window gave 0.030 (row 8) | 0.12–0.14. M: one LNB over 5 min, one server over 1 h with ambient rising (rows 5, 7) | 0.36–0.58. D: one hot dongle's daily cycle as a sinusoid; a 7 °C/h ramp on a 0.2–0.3 ppm/°C slope (rows 9, 10) |
| HVAC and airflow | 0.03–0.05. D: a 0.05 ppm oscillation in one machine-room PC (row 3) | 0.83 over 30 min; about 1.1 over 15–60 s. M: one laptop under a fan; two transceivers at fan transitions (rows 12–14) | 10. D, model only: ±2 °C at a 1 ppm/°C crystal every 20 min (row 15). 5.0 if one 0.3 ppm furnace-start excursion took 60 s (Table 5, row 2) |
| Load change | ≥0.11. M secant: one server, 90-min load periods (row 16) | ≥3.1–3.2 over 15 min. M secant: one phone under a game load (row 18) | 5–30. X: handset design figures and a cellular simulation assumption (rows 19, 20) |
| Warm-up, cold start and self-heating from idle | 0.2–2.5. M (plot): ten LoRa modules over 5–20 min; one oscillator over its first 20 s (rows 24, 25) | 13–19 over 5 min. M secant: one dongle; three boards (rows 21, 23) | ≥37 over the first 10 s. M (plot) with a fitted total: one oscillator powered on at the cold extreme (row 26). 17–36 initial if the dongle's curve is exponential (D, row 22). 33–62 is a simulation (X, row 30) |
| Transmit duty and key-down | 0.26–0.37 over 15 min. M: two transverters at 50 % duty (row 32) | 11.25 at 10 s, 4.3 at 60 s, 0.7 at 7 min. M trace (plot): one SDR board, instrument not stated (row 31) | 22–87 over 2 s. M via a maker's curves: an analogue module, crystal beside a +15 dBm amplifier (row 33). About 125–150 over 1 s and 600: X, patents (rows 34, 35) |
| Vehicle | No measurement | No measurement | 0.3–17 at 0.5–1 °C/min; 3–83 at 5 °C/min. D: slope of 0.04–1 ppm/°C × a vendor's test ramps (row 42) |
| Outdoors: sun, cloud, shade | 0.05–0.11. M excursion ÷ assumed traverse: two LNBs moving 1–3 ppm in a day (rows 36, 38) | 0.64–2.6. Model: sun step on one LNB with a fitted 15-min time constant (row 37). 13.5–27 over 3–4 min only if an ambiguous reading belongs to a dongle (row 39) | 5.3–27. D: a measured cloud event above 1.6 °C/min × 0.2–1.0 ppm/°C (row 40). 83. D: 1 ppm/°C × 5 °C/min (row 42). Shade: not measured |
| Thermal shock | 3.3–3.9 over 30 min. M secant: one dongle from a refrigerator (row 44) | 7.8 over 30 min. M secant: one dongle from a freezer under a lamp, weak reference (row 43) | 18–47 initial. D: exponential assumed (row 43). 78–2000. D upper bound: crystal assumed to follow a sensor heated at 2 °C/s (row 45) |
| Humidity | Not found | Not found | Not found |

**Table 12. Class (b): cheap SSB radio crystals.** "Analogue" marks a figure from equipment that is not a CB or Si4732 radio.

| Condition | Moderate | Severe | Worst case |
|---|---|---|---|
| Settled and warmed | 0.04. [A/C]: two CB radios in a vehicle, 50 Hz per daily cycle as a 12 h secant (Table 4, row 7). 0.12. M secant, analogue: one portable receiver over 7 h (Table 5, row 1) | 0.28. X: non-TCXO amateur specification of ±1 ppm per hour (Table 5, row 3). No measurement at this level | 1.1. D model: Bearcat slope × 0.1 °C/min |
| HVAC and airflow | 0.3–2.3. D: a 1 °C air cycle of 5–10 min half-period on slopes of 0.165–0.676 ppm/°C ([trace review][rev-trace]) | 1.0–5.0. M excursion with an assumed duration of 300–60 s, analogue: one SDR-1000 at furnace start (Table 5, row 2) | 5.6. D model: Bearcat slope × 0.5 °C/min at the crystal. A tuning fork 20 °C from turnover at 0.2 °C/min gives 5.3 ([SSB review][rev-ssb]) |
| Load, battery, charging | Not found | Not found | Not found |
| Warm-up and cold start | 2.4–3.0 over 12–30 min. M secants, analogues: one QDX rev 1, one PL-880 (Table 5, rows 4, 6). X: specifications allow 1.1–2.0 as a first-hour average | 5.7 over 50 min. M secant, analogue: one SDR-1000 (Table 5, row 7). **No CB or Si4732 measurement** | 18–25 over 15–20 min. [A]: one CB radio on its own 100 Hz display (Table 4, row 6); 49–74 initial if exponential (D). 6–16. D: 300–400 Hz [A] ÷ an assumed 15–30 min. 36 over 10 min. M, wider class: one LC oscillator (Table 5, row 12) |
| Transmit duty and key-down | 1.3 per WSPR frame. X: a kit maker's statement; ±1.3 [A] for one transceiver without TCXO (Table 5, rows 9, 10) | 2.0 over 35 min. M secant, analogue: one QDX rev 1 at 5 W. 4.4 over 2 min. [A]: one unknown transmitter on a waterfall (Table 5, rows 5, 11) | 22–87 over 2 s. Analogue module (Table 1, row 33). **No key-down figure of any kind for a CB radio** |
| Vehicle | 0.04 warmed, as above. Cold start "unusable until it warms up", unquantified [A] (Table 4, row 8) | 11–27. D model: Bearcat slope × 1–2.4 °C/min. 11–33. D: the 19.5 ppm between the 0 and +30 °C soak points crossed in 30–10 min | 20–40. D: tuning fork 30 °C from turnover × 0.5–1 °C/min, datasheet coefficient. 56. D: Bearcat slope × 5 °C/min |
| Outdoors: sun, cloud, shade | No measurement | 8–27. D: a measured cloud event above 1.6 °C/min × 0.3–1.0 ppm/°C ([recent-literature review][rev-recent]) | 21–43. D: tuning fork at 45 °C × 1.6 °C/min, measured and datasheet coefficients |
| Thermal shock | No measurement | 3.6–7.8 over 30 min. M secants, analogue: two dongles | Not found |
| Humidity | Not found | Not found | Not found |
| Retuning an Si4732 receiver | Not a slew | Steps to about 13.5 ppm (Table 7) | Not characterised |

## Where sources disagree

**First-round reviews against the gap-closing reviews**

1. **Largest measured rate.** The PC review names the 13.3 ppb/s five-minute secant of one dongle as the largest measured for an ordinary device. The gap-closing reviews add 14–19 ppb/s over five minutes (three boards), 11.25 ppb/s at 10 s (one Pluto) and at least 37 ppb/s over 10 s (one oscillator at the cold extreme).
2. **How far a secant understates the peak.** The PC review bounds the 1–10 s rate near 1.2–2.7 times the five-minute secant, on a single thermal time constant of 2–15 minutes. The two short traces found later have fast paths of seconds to tens of seconds. The Pluto's 10 s rate is 5.0 times its seven-minute mean [derived above].
3. **Verdicts on the allowances** differ as tabulated above, mainly because the later reviews found transmit-start and first-second figures.
4. **Tuning-fork coefficient.** −0.04 (datasheets), −0.034 ± 0.006 (measured, first round) and about −0.02 (measured on the −0.04 part, gap-closing). At 45 °C the slopes are −1.6, −1.36 and −0.8 ppm/°C.
5. **Does drift in an ATS receiver equal the tuning-fork coefficient?** That was the project's on-file inference. The 2025–2026 reports weaken it: the same error appears with an external clock, and the oscillator is corrected in steps.
6. **AT slope near room temperature.** The recent-literature review finds 0.5–1.15 ppm/°C only at the ends of the −40 to +85 °C range on its lots. The one CB radio shows 0.61–0.68 between 0 and 30 °C, and one desktop PC 0.64 against CPU temperature. A whole radio is not one crystal, and a CPU sensor is not the crystal.
7. **CB slope.** 0.676 ppm/°C (chamber, one Bearcat) against 0.165 ppm/°C (vehicle, two Galaxy units).
8. **HVAC ramp assumed at a CB crystal.** The SSB review uses 0.2–0.5 °C/min and gets 2.3–5.6 ppb/s. The trace review uses a 1 °C cycle of 5–10 minute half-period and gets 0.3–2.3. The [environments note][note20] puts HVAC inside a case at 0.02–0.07 °C/min.
9. **Transmit self-heating.** 22–87 ppb/s (maker's curves at +15 dBm), about 125–150 (patents at about 22 dBm), 25 (a standards assumption) and 600 (a patent's worst case). The recent-literature review treats higher power as a sufficient explanation for the first two.
10. **IC-746 and IC-910 chirp.** The source and the SSB review call it a TCXO chirp caused by TCXO supply voltage. The trace review notes that the IC-746PRO and IC-7400 standard reference is not a TCXO. The anecdote names the IC-746 and IC-910; the specification read is the IC-746PRO's.
11. **Which Hermes-Lite.** The SSB review attributes the report of 60–70 % fewer FT8 decodes to a Hermes-Lite 1, with the designer saying version 2 fixed it. The trace review cites the same thread as a Hermes-Lite 2 ([Hermes-Lite group][hermes]). Version 2 has a TCXO, so the class of the report depends on which is right.
12. **Units in ATS Mini discussion 73.** Two V1 boards and one V3 (SSB review) against two V1 boards and one ATS-20+ (trace review).
13. **QDX post-transmit slope.** 0.24 ppb/s from a 0.55 Hz return at an assumed 10 MHz (SSB review) against 0.23 ppb/s from 0.75 Hz at 14.0971 MHz (trace review's script). The agreement is partly coincidence.
14. **The 4 ppm of the dongle.** "At most 4 ppm in the first 5 minutes" (PC review, making 13.3 ppb/s the secant) against "at least 13.3 ppb/s", since the excursion may have taken less than 300 s (SSB review).
15. **WSPR drift field.** The database documentation gives a range of −3 to 3 with an uncertain unit ([wspr.live][wsprlive]). The decoder source searches −4 to +4, and the census counts reports of 4 on every band. User guides label the column hertz per minute; the census reads 1 Hz per 110.6 s from the source. The SSB review's ±4 Hz limit and the census's 4.5 Hz search limit give 2.6 and 2.89 ppb/s on 14 MHz.

**Between sources**

16. **How unstable a datacentre clock is.** One paper argues that 200 ppm is an order of magnitude too conservative and that most apparent instability is measurement noise ([Najafi and Wei 2022][graham]). Another reports a cooling failure that exceeded the configured bound ([Sundial][sundial]). Neither publishes the data to reconcile them.
17. **Temperature coefficient.** The textbook 1 ppm/°C against 0.04–0.68 measured in place.
18. **Audio clocks.** A simulation with ±10 ppm transients and 1.25 ppm of steady wander ([Gburrek et al. 2022][gburrek]) against bench data of about 2 ppm and under 1 ppm on two devices, which that paper itself cites ([DL4YHF][dl4yhf]).
19. **Skew constancy.** Constant to 1–2 ppm for a settled machine ([Kohno et al.][kohno]) against ±1.6 ppm under deliberate load ([Murdoch][murdoch]). They agree once the condition is stated.

**Inside sources, as the reviews flag them**

20. The rtl-sdr.com freezer test describes 30 minutes of operation and an animation of 15 or 30 minutes.
21. The author of Table 1's row 8 writes of "a few Hz per second" (0.2–0.5 ppb/s); his own fit is 0.296 Hz/s.
22. Row 39 leaves open whether the LNB or the dongle moved. The transponder-user figure does not say which frequency it refers to.
23. A Cobra 2000 thread writes 2.5 kHz as read from its counter and answers it as 250 Hz; neither is used.
24. Haapala et al.: sixteen oscillators from two makers in the text, sixteen per maker in the figures; activity dips of 2–20 ppm in the text, about 3 ppm in a table.
25. One patent gives 0.15 ppm in one place and 1.5 ppm in another for what reads as the same drift ([US 10,944,359][us10944359]).
26. LibriWASN summarises its offsets as within ±20 ppm with one value at −23.18 ppm.
27. If the Mica2 clock's nominal is 921.6 kHz, both nodes read about +230 ppm high. The nominal is the PC review's assumption.
28. In the Graham paper, "nearly 1 ms" of accumulated error refers either to a 25 s slope (40 ppm) or to the whole test.

**Inside the reviews, found while this note was written**

29. The PC review says ±100 ppm "holds in every referenced measurement opened" and names +105 ppm as the largest.
30. The PC review's summary calls the two lower allowances conservative "by about 10 to 20 times"; its detailed comparison gives 5–12 and 8–16 times.
31. The PC review describes the audio survey as 36 rows covering 25 models in one section and 21 rows from 20 models in another, without saying how one reduces to the other. It also counts six temperature coefficients measured in place where it lists five.
32. The PC review gives the same Pentium II two cycle-counter frequencies in two tests, 349.2 and 350.8 MHz, 0.46 % apart [derived: 1,591,800 ÷ 349,205,333]. It does not comment. The coefficient and load figures are differences within each test and are unaffected.
33. The SSB review calls the Bearcat curve monotonic; it rises by 0.52 ppm between −30 and −20 °C.
34. The same Bearcat reads +368 to +370 Hz at 0 °C and −282 to −285 Hz at +40 °C in the report's Canadian table. That is +13.5 and −10.5 ppm against +15.88 and −9.49 ppm in the temperature table [derived: 368 and 285 ÷ 27.185]. The SSB review quotes both without comment.
35. The trace review treats the outdoor LNB of row 36 as a crystal-referenced PLL unit and cites −0.14 ppm/°C as an LNB crystal's slope, while recording that the source does not state whether the unit is a PLL or a DRO type.
36. The trace review's "about 7 to 21 ppb/s" for the Icom chirp has no counterpart in the SSB review, which gives no magnitude. It comes from the TCXO review, which is not an input here.
37. Equipment sits in different classes in different reviews: the RTL-SDR in both, the SDR-1000 with low-cost radios, the heated IC-746PRO with free-running crystals.

## What was not found

- **A frequency-against-time measurement of any CB SSB radio**, through warm-up, key-down or a vehicle transient, and of **any ATS-20, ATS-25, ATS Mini or other Si4732/Si4735 receiver**, in three rounds of searching. Also none for Tecsun DSP sets, the XHDATA D-808, Belka, Malahit or a KiwiSDR without GPS.
- A second CB type-approval table, and so any unit-to-unit or model-to-model spread. Any key-down figure for a CB radio. The architecture of current DDS or TCXO export radios.
- The crystal fitted to an ATS receiver, its turnover, and any effect of battery voltage, charging or sleep modes on frequency.
- A PC oscillator's rate at 1 s to 1 min against an adequate reference. A time series of a phone's or recorder's audio clock through power-up or wake-up.
- **A class (a) clock measured in a vehicle (CB figures are anecdotal or [A/C]), anything measured in deliberate shade, through a sun-and-cloud transition at second resolution, or under changing humidity.** The posted 25–30 hour LNB traces are images behind a login.
- A pairwise slew distribution; a distribution or quantile set of ppb/s for any class in the field; an HVAC signature in the stability of a free-running crystal with the cycle identified.
- The peak rate in the first 1–60 s after key-down for any HF radio of class (b). Step statistics for any device. Any measurement during PLL relock, band change, mode change or clarifier movement, or of an Si4732 step without retuning.
- A measurement since 2015 of the dynamic (dT/dt) coefficient of a small AT crystal.
- The effect of spread-spectrum clocking on timekeeping; MEMS oscillators in PCs and their compensation steps; Bluetooth, USB and resampler effects on audio clocks; the audio standards' tolerance clauses.
- A published breakdown of WSPR, FST4W or FT8 drift by transmitter type.
- **Opened sources that gave no rate.** About 35 laboratory-style reviews (ARRL, RadCom, AB4OJ/VA7OJ) contain no drift test beyond two by one reviewer ([AB4OJ index][ab4oj-index]). [Zander and Murdoch 2008][zander] gives no magnitudes. [Gogoi et al. 2019][gogoi] reports no phone clock drift. The receiver-network papers delegate accuracy to a GPS-disciplined oscillator.

## Limits of this note

- **This note opened no source.** It relies on the reviews' readings, including values read from plots. The reviews' arithmetic was re-checked by hand while this note was written, with only rounding differences found; their scripts were not re-run.
- **Both first-round reviews ran out of web-search allowance.** The PC review stopped about two thirds of the way through; its unsearched topics and its not-accessed list are under "Gaps" in its last section ("Recent work (2018 to 2026) … and the access record"). The SSB review stopped part-way and could not read the FCC report sites; its list is under "Gaps" in its section 10. The gap-closing reviews had working search and list what they could not open in the trace review's closing section (d) and the recent-literature review's section 7(d).
- **Most figures are single units.** Unit-to-unit spread of rate is essentially unmeasured in both classes. No sample is random.
- **Secants are lower bounds**, and several windows are assumed. Rows marked D or X are not measurements.
- **References are weak in places**: broadcast signals, a second receiver, an unspecified counter, a radio's own display, a time signal through the ionosphere at 1 Hz resolution. The Pluto trace names no instrument.
- **Analogues come from other frequency ranges and package sizes.** The module and patent key-down figures are for millimetre-scale crystals beside an amplifier.
- **The census** is community data with strong selection and censoring. **The clock-pair run** is one laptop, pairwise, on one evening.
- **Carrier-referred rates** equal reference rates only where one reference makes the whole carrier.
- Material on ±0.5 ppm TCXO transceivers in the same reviews is in the [TCXO note][note31] and is used here only where it reclassifies something.

## Sources

Links and DOIs are copied from the reviews.

**Peer-reviewed [P], including workshop, conference and thesis**

- [Levine 2020, J. Res. NIST][levine], DOI 10.6028/jres.125.008
- [Veitch, Babu and Pásztor 2004, IMC][veitch], DOI 10.1145/1028788.1028817
- [Ridoux, Veitch and Broomhead 2012, IEEE/ACM ToN][ridoux], DOI 10.1109/TNET.2011.2158443
- [Kohno, Broido and Claffy 2005][kohno], DOI 10.1109/TDSC.2005.26
- [Murdoch 2006, ACM CCS][murdoch], DOI 10.1145/1180405.1180410; [Zander and Murdoch 2008, USENIX Security][zander]
- [Marouani and Dagenais 2008][marouani], DOI 10.1155/2008/583162
- [Najafi and Wei 2022, Graham, NSDI][graham]; [Geng et al. 2018, Huygens, NSDI][huygens]; [Li et al. 2020, Sundial, OSDI][sundial]
- [Mills and Kamp, PTTI 2000][mills-nano]; [Mills, PTTI 1996][mills-ptti]
- [Wang and Li 2019, WSTS preprint][wangli] (workshop)
- [Gburrek, Schmalenstroeer and Haeb-Umbach 2022, ICASSP][gburrek], DOI 10.1109/ICASSP43922.2022.9746284
- [Sommer 2011, ETH thesis][sommer], DOI 10.3929/ethz-a-006712401
- [Castillo-Secilla, Palomares and Olivares 2013, Sensors][castillo], DOI 10.3390/s130810981
- [Elsts et al. 2016, LCN Workshops][elsts2016], DOI 10.1109/LCN.2016.042; [Elsts et al. 2018, IEEE TII][elsts2018], DOI 10.1109/TII.2017.2778746
- [Schmid et al. 2008, HotPower][schmid] (workshop)
- [Calvo-Palomino et al. 2017, LTESS-track, WiNTECH][ltess], DOI 10.1145/3131473.3131481 ([second copy][ltess-alt])
- [Hofmann, Storek and Knopp 2021, IEEE ICC][hofmann], DOI 10.1109/ICC42927.2021.9500616
- [Haapala, Liscidini and Halonen 2020, IEEE TCAS-I][haapala], DOI 10.1109/TCSI.2020.2973908
- [Givehchian et al. 2022, IEEE S&P][givehchian], DOI 10.1109/SP46214.2022.9833758
- [Bednarz et al. 2024, Sensors][bednarz], DOI 10.3390/s24041053
- [Gogoi et al. 2019, Electronics][gogoi], DOI 10.3390/electronics8010005
- [Griffiths et al. 2022, TAPR DCC][dcc2022] (conference paper, not journal-refereed)

**Preprints**

- [Albousayri and Hamdaoui 2026, arXiv:2607.25070][albousayri]; [Shen et al., arXiv:2101.01668][shen] (conference version DOI 10.1109/INFOCOM42981.2021.9488793); [Xie, Peng and Zhang, arXiv:2412.07269][xie]; [LibriWASN, arXiv:2308.10682][libriwasn]; [Ardizzon et al., arXiv:2501.15123][ardizzon]
- [Passmore 2026, engrXiv][passmore], DOI 10.31224/8756 (community measurement, not peer-reviewed)

**Standards, rules and regulatory test reports [S]**

- [47 CFR §95.965][fcc]; [ETSI EN 300 433 V2.1.1][etsi433]; [Timco report 26AUT12, Uniden Bearcat 980 SSB][timco]; [3GPP TR 45.820 V13.1.0][tr45820]; [Sigfox oscillator drift guidelines (wiki mirror)][sigfox]

**Manufacturer documents [M] and patents [M-pat]**

- [Si4730/31/34/35-D60 datasheet][si4735-ds]; [Epson FC2012AN][epson]; [ATS Mini manual][atsmini-manual]; [Cobra 148 GTL manual][cobra-manual]
- [QDX assembly manual rev 1.22][qdx-manual]; [QRP Labs AN001][an001]; [Semtech AN1200.37][semtech37]; [ST AN5646][st-an5646]; [u-blox UBX-20056846][ublox]; [Analog Devices Pluto wiki][pluto-wiki]; [SiTime blog][sitime-blog]
- Transceiver specifications: [IC-706MKIIG][ic706], [IC-7400][ic7400]; third-party transcriptions [FT-817][ft817], [FT-857D][ft857d], [FT-450D][ft450d], [IC-718][ic718], [TS-590SG][ts590]; [Yaesu FT-7B, via Wikipedia][ft7]
- [Linux kernel timekeeping][kernel]; [Android GnssClock][gnssclock]
- Patents: [US 7,012,563][us7012563]; [US 8,847,819][us8847819]; [US 11,239,796][us11239796]; [US 10,944,359][us10944359]; [US 10,708,875][us10708875]; [US 9,197,254][us9197254]; [US 9,476,989][us9476989]

**Laboratory-style reviews [L]**

- [AB4OJ, IC-9700 report][ab4oj-9700]; [AB4OJ report index][ab4oj-index]; [QST, October 2002][qst2002] (secondary table)

**Community measurements [C]**

- Clocks and audio: [NTP FAQ][ntpfaq]; NTPsec ["Heat it Up"][ntpsec-heat], ["Finding zero TC"][ntpsec-zero], ["More Heat"][ntpsec-more]; [Pivarnik 2025][pivarnik]; [DL4YHF calibration page][dl4yhf]; [DL4YHF EbNaut receiver][dl4yhf-ebnaut]; [protyposis.net][protyposis]; [jorisvr.nl][jorisvr]; [softsolder][softsolder] ([C/A])
- SDR, LNB and microwave: [rtl-sdr.com freezer test][rtlsdr-us]; [rtl-sdr.com thermal-drift posts][rtlsdr-tag]; [Kalberla 2015][kalberla]; [febo.com SDR-1000][febo-sdr1k]; [DD1US][dd1us]; [ZS6BTE][zs6bte]; [SARA list][sara]; [N1BUG][n1bug]; [W6PQL][w6pql]; [ON7EQ][on7eq]; [Haystack VSRT memo 078][haystack]; [PA1EJO][pa1ejo]; [Klofas][klofas-kiwi]
- Radios and receivers: [SWLing Post, PL-880][pl880]; [Hayward, QST December 1993 (transcription)][hayward]; [ats-mini pull request 197][pr197]; [ats20_ats_ex issue 44][ats20-issue44]; [G0MJI][g0mji]
- [C/A]: [ats-mini discussion 73][ats73]; [ats-mini discussion 377][ats377]; [ats20_ats_ex firmware][ats20fw]; [Neufeld][neufeld]; [AMSAT-DL forum, Octagon thread][amsat-octagon]

**Anecdote and forum statements [A]**

- CB: Copper Talk [August 2006][ct-2006a], [October 2006][ct-2006b], [February 2005][ct-2005], [tuning guide][ct-guide]; WorldwideDX ["SSB Stability"][wwdx-ssb], [Cobra 148GTL][wwdx-148], [Galaxy radio drift][wwdx-galaxy] and [its page 2][wwdx-galaxy-p2], [RCI-6300F150][wwdx-rci], [Galaxy in a vehicle][wwdx-galaxy2] ([A/C]), [SS-158EDX][wwdx-ss158], [Magnum S9][wwdx-magnum]
- Other: [hackrf-dev][hackrf]; [SatNOGS forum][satnogs]; [EI7GL][ei7gl]; [N6GN, 2 m WSPR group][n6gn]; [Hermes-Lite group][hermes]; [NZ0I][nz0i]; [N9EWO, ATS-25][n9ewo-ats25]; [uSDX beacon notes][usdx-beacon]; [WA1CYB][wa1cyb]; [DK7AC][dk7ac]; [GM8OTI][gm8oti]; [OZ1BXM][oz1bxm]; [G4ELI][g4eli]; [Wolters][wolters]; AMSAT-DL forum [drift captures][amsat-captures], [usable LNBs][amsat-usable], [software correction][amsat-software]

**Project documents and measurements made in this pass**

- Reviews: [free-running computer and audio clocks][rev-pc]; [low-cost SSB radio references][rev-ssb]; [radio frequency-against-time traces][rev-trace]; [recent literature][rev-recent]
- Measurements: [WSPR drift census][census] and [its results][census-results], with the decoder source [wsprd.c][wsprd] and the database at [wspr.live][wsprlive]; [clock pair in one laptop][pair] and [its run summary][pair-results]
- Arithmetic: [literature-checks][checks] (`free_running_clock_rate_conversions.py`, `low_cost_ssb_slew_arithmetic.py`, `radio_frequency_time_trace_conversions.py`, `recent_literature_rate_conversions.py`, each with its output)
- Related notes: [environments and temperature rates][note20]; [TCXO transceivers][note31]; [allowances against the evidence][note50]

[rev-pc]: reviews/review-free-running-computer-audio-clocks.md
[rev-ssb]: reviews/review-low-cost-ssb-radio-references.md
[rev-trace]: reviews/review-radio-frequency-time-traces.md
[rev-recent]: reviews/review-recent-literature-thermal-dynamics-and-device-drift.md
[census]: ../../../_appraisal/oscillator/Fable-5.2/wspr-drift/README.md
[census-results]: ../../../_appraisal/oscillator/Fable-5.2/wspr-drift/results/summary.md
[pair]: ../../../_appraisal/oscillator/Fable-5.2/host-clock-pair/README.md
[pair-results]: ../../../_appraisal/oscillator/Fable-5.2/host-clock-pair/results/run-2026-12-12.summary.md
[checks]: ../../../_appraisal/oscillator/Fable-5.2/literature-checks/
[note20]: 20-environments-and-temperature-rates.md
[note31]: 31-tcxo-transceivers.md
[note50]: 50-allowances-against-the-evidence.md
[levine]: https://pmc.ncbi.nlm.nih.gov/articles/PMC9017020/
[wangli]: https://arxiv.org/abs/1903.00545
[veitch]: https://infoscience.epfl.ch/record/110272
[ridoux]: https://tklab.feit.uts.edu.au/~darryl/Publications/feedforward_ToN_camera.pdf
[kohno]: https://www.caida.org/catalog/papers/2005_fingerprinting/KohnoBroidoClaffy05-devicefingerprinting.pdf
[murdoch]: https://www.cs.princeton.edu/courses/archive/fall15/cos518/papers/hotornot.pdf
[zander]: https://www.usenix.org/legacy/event/sec08/tech/full_papers/zander/zander_html/index.html
[marouani]: https://publications.polymtl.ca/5017/11/2008_Marouani_Internal_clock_drift_estimation_computer.pdf
[graham]: https://www.usenix.org/system/files/nsdi22-paper-najafi_1.pdf
[huygens]: https://www.usenix.org/system/files/conference/nsdi18/nsdi18-geng.pdf
[sundial]: https://www.usenix.org/system/files/osdi20-li_yuliang.pdf
[mills-nano]: https://www.eecis.udel.edu/~mills/database/papers/nano/nano2.pdf
[mills-ptti]: https://www.eecis.udel.edu/~mills/database/papers/ptti.pdf
[ntpfaq]: https://www.ntp.org/ntpfaq/NTP-s-sw-clocks-quality/
[ntpsec-heat]: https://blog.ntpsec.org/2017/02/01/heat-it-up.html
[ntpsec-zero]: https://blog.ntpsec.org/2017/03/28/Finding_zero_TC.html
[ntpsec-more]: https://blog.ntpsec.org/2017/03/21/More_Heat.html
[pivarnik]: https://austinsnerdythings.com/2025/11/24/worlds-most-stable-raspberry-pi-81-better-ntp-with-thermal-management/
[kernel]: https://www.kernel.org/doc/html/latest/virt/kvm/x86/timekeeping.html
[gnssclock]: https://developer.android.com/reference/android/location/GnssClock
[gogoi]: https://www.mdpi.com/2079-9292/8/1/5/htm
[gburrek]: https://arxiv.org/abs/2110.12820
[protyposis]: https://protyposis.net/clockdrift/high-precision-audio-drift-measurements-with-gps/
[libriwasn]: https://arxiv.org/abs/2308.10682
[dl4yhf]: https://www.qsl.net/dl4yhf/speclab/frqcalib.htm
[dl4yhf-ebnaut]: https://qsl.net/dl4yhf/speclab/EbNaut_Rcvr.htm
[sommer]: https://www.research-collection.ethz.ch/server/api/core/bitstreams/71c836a1-cdf2-4d1a-b671-8a8c027f5a7f/content
[castillo]: https://pmc.ncbi.nlm.nih.gov/articles/PMC3812638/
[elsts2016]: https://user.it.uu.se/~atiel485/tsch-microsecond-sync.pdf
[elsts2018]: https://e-archivo.uc3m.es/bitstream/10016/27087/1/temperature_IEEETII_2018_ps.pdf
[schmid]: https://usenix.org/legacy/event/hotpower08/tech/full_papers/schmid/schmid.pdf
[ardizzon]: https://arxiv.org/abs/2501.15123
[ltess]: https://dspace.networks.imdea.org/bitstream/20.500.12761/433/1/paper.pdf
[ltess-alt]: https://www.lenders.ch/publications/conferences/WINTECH17.pdf
[rtlsdr-tag]: https://www.rtl-sdr.com/tag/thermal-drift/
[rtlsdr-us]: https://www.rtl-sdr.com/?p=4384
[kalberla]: https://lso.fe.uni-lj.si/literatura/Razno/Diplome/Radioteleskop/kljuci/rtl_R820T2%281%29.pdf
[satnogs]: https://community.libre.space/t/ppm-drift-for-new-satnogs-station/6751
[hackrf]: https://mid.mail-archive.com/hackrf-dev@greatscottgadgets.com/msg02307.html
[jorisvr]: https://jorisvr.nl/article/arduino-frequency
[softsolder]: https://softsolder.com/2010/01/22/arduino-pro-ceramic-resonator-frequency-compensation
[sitime-blog]: https://www.sitime.com/company/newsroom/blog/top-8-influencers-stability-precision-timing
[us7012563]: https://patents.google.com/patent/US7012563B1/en
[us8847819]: https://patents.google.com/patent/US8847819B2/en
[fcc]: https://www.law.cornell.edu/cfr/text/47/95.965
[etsi433]: https://www.etsi.org/deliver/etsi_en/300400_300499/300433/02.01.01_60/en_300433v020101p.pdf
[timco]: https://www.billswebspace.com/Uniden%20Bearcat%20980%20Test%20Report.pdf
[cobra-manual]: https://www.rigpix.com/cbfreeband/cobra_148gtl_manual_newer.pdf
[wwdx-ssb]: https://www.worldwidedx.com/threads/ssb-stability-can-it-be-improved.95378
[wwdx-148]: https://www.worldwidedx.com/threads/cobra-148gtl-this-issue-has-me-stumped.228935/
[wwdx-galaxy]: https://www.worldwidedx.com/threads/galaxy-radio-drift.232820/
[wwdx-galaxy-p2]: https://www.worldwidedx.com/threads/galaxy-radio-drift.232820/page-2
[wwdx-rci]: https://www.worldwidedx.com/threads/rci-6300f150-freq-counter.262412/
[wwdx-galaxy2]: https://www.worldwidedx.com/threads/was-12oclock-now-1o-thirty.111777/page-2
[wwdx-ss158]: https://www.worldwidedx.com/threads/superstar-ss-158-edx.132059/
[wwdx-magnum]: https://www.worldwidedx.com/threads/magnum-s9-175.95989/page-4
[ct-2006a]: http://www.copperelectronics.com/discus4/messages/29/93025.html
[ct-2006b]: http://www.copperelectronics.com/discus4/messages/34/94021.html
[ct-2005]: http://www.copperelectronics.com/discus4/messages/34/77888.html
[ct-guide]: http://www.copperelectronics.com/discus4/messages/7750/73644.html
[si4735-ds]: https://www.skyworksinc.com/-/media/Skyworks/SL/documents/public/data-sheets/Si4730-31-34-35-D60.pdf
[epson]: https://download.epsondevice.com/td/pdf/td_xtal_32khz/FC2012AN_X1A0001710005_en.pdf
[ats20fw]: https://github.com/goshante/ats20_ats_ex
[ats20-issue44]: https://github.com/diqezit/ats20_ats_ex/issues/44
[atsmini-manual]: https://esp32-si4732.github.io/ats-mini/manual.html
[ats73]: https://github.com/esp32-si4732/ats-mini/discussions/73
[ats377]: https://github.com/esp32-si4732/ats-mini/discussions/377
[pr197]: https://github.com/esp32-si4732/ats-mini/pull/197
[neufeld]: https://peterneufeld.wordpress.com/2025/06/13/si4732a-minirx-modifications/
[n9ewo-ats25]: https://www.qsl.net/n9ewo/ats25.html
[pl880]: https://swling.com/blog/2015/08/guest-post-richard-tests-the-frequency-stability-of-the-tecsun-pl-880
[qdx-manual]: https://qrp-labs.com/images/qdx/manual_1_22.pdf
[an001]: https://qrp-labs.com/images/appnotes/AN001_A4.pdf
[usdx-beacon]: https://github.com/kholia/uSDX_Beacon
[hermes]: https://groups.google.com/g/hermes-lite/c/vD_hmoyAa9A
[nz0i]: https://groups.google.com/g/receiver-development-platform/c/igZDPQjMGv8
[wsprlive]: https://wspr.live/
[wsprd]: https://sourceforge.net/p/wsjt/wsjtx/ci/master/tree/lib/wsprd/wsprd.c
[dcc2022]: https://web.tapr.org/tech_docs/DCCpapers/2022%2002.pdf
[ei7gl]: https://ei7gl.blogspot.com/2020/05/wspr-problems-at-28-mhz.html
[n6gn]: https://groups.google.com/g/2-meter-wspr/c/-hDK071K1iM
[g0mji]: https://www.qsl.net/g0mji/IC-7300%20A%20Wsprers%20View.html
[febo-sdr1k]: https://www.febo.com/geekworks/sdr1k/sdr1k_vf/index.html
[klofas-kiwi]: https://klofas.com/blog/2022/adding-bodnar-gpsdo-to-kiwisdr/
[wa1cyb]: https://www.amsat.org/wordpress/wp-content/uploads/2018/02/2017Symposium-SDR-Freq-Calibration.pdf
[hayward]: https://www.robkalmeijer.nl/techniek/electronica/radiotechniek/hambladen/qst/1993/12/page37/
[ft7]: https://en.wikipedia.org/wiki/Yaesu_FT-7(B)
[qst2002]: https://fmt.arrl.org/FMTOct2002QST.pdf
[semtech37]: https://cdn.sparkfun.com/assets/f/f/b/4/2/SX1262_AN-Recommendations_for_Best_Performance.pdf
[hofmann]: https://arxiv.org/abs/2101.06016
[sigfox]: https://github-wiki-see.page/m/sigfox-tech-radio/sigfox-ep-lib/wiki/Oscillator-drift-guidelines
[st-an5646]: https://www.st.com/resource/en/application_note/an5646-how-to-select-a-32-mhz-hse-oscillator-for-stm32wl5xex-mcus-stmicroelectronics.pdf
[ab4oj-9700]: https://www.qsl.net/ab4oj/icom/ic9700/9700notes.pdf
[ab4oj-index]: https://www.qsl.net/ab4oj/test/reports.html
[ic706]: https://www.manualslib.com/manual/75716/Icom-I706mktmg.html?page=69
[ic7400]: https://www.manualslib.com/manual/605931/Icom-Ic-7400.html?page=112
[ft817]: https://www.rigpix.com/yaesu/ft817.htm
[ft857d]: https://www.rigpix.com/yaesu/ft857d.htm
[ft450d]: https://www.rigpix.com/yaesu/ft450d.htm
[ic718]: https://www.rigpix.com/icom/ic718.htm
[ts590]: https://www.rigpix.com/kenwood/ts590sg.htm
[pluto-wiki]: https://wiki.analog.com/university/tools/pluto/users/phase_noise
[zs6bte]: https://www.qsl.net/zs6bte/LNB%20Test%20Results.htm
[passmore]: https://engrxiv.org/preprint/view/8756/version/11225
[amsat-octagon]: https://forum.amsat-dl.org/index.php?thread/7-octagon-oslo-pll-lnb-with-external-reference/&pageNo=2
[amsat-captures]: https://forum.amsat-dl.org/index.php?thread/60-captures-of-pll-lnb-drifts-over-time-with-without-mods/
[amsat-usable]: https://forum.amsat-dl.org/index.php?thread/3265-lnb-current-usable-ones-with-pll-for-nb-transponder/
[amsat-software]: https://forum.amsat-dl.org/index.php?thread/136-software-lnb-drift-correction/
[sara]: https://groups.google.com/g/sara-list/c/aMRp-euk4k4
[wolters]: https://www.florian-wolters.de/posts/lnb-modification-for-eshail-2-slash-qo-100/
[gm8oti]: https://www.gm8oti.uk/geostationary/lnb-tests-indoors/
[oz1bxm]: http://www.oz1bxm.dk/sat/QO100-rig.html
[g4eli]: https://www.sdr-radio.com/g4elis-qo-100-station
[n1bug]: http://www.n1bug.com/10ghz/
[dd1us]: https://www.dd1us.de/Downloads/drift%20measurements%20Adalm-Pluto%20rev1.pdf
[dk7ac]: https://www.dk7ac.de/QO-100/Baubeschreibung%20QO-100.pdf
[pa1ejo]: https://pa1ejo.wordpress.com/2026/01/10/qo100-ft4-ft8-frequency-stability/
[w6pql]: http://www.w6pql.com/oven/load_table.htm
[on7eq]: https://www.qsl.net/o/on7eq/projects/ic746pro_ic7400_master_oscillator_sync.htm
[haystack]: https://www.haystack.mit.edu/wp-content/uploads/2020/07/memo_VSRT_078.pdf
[haapala]: https://doi.org/10.1109/TCSI.2020.2973908
[ublox]: https://content.u-blox.com/sites/default/files/MAX-TCXO-to-Crystal-MigrationGuide_AppNote_UBX-20056846.pdf
[us10944359]: https://patents.google.com/patent/US10944359B2/en
[us9197254]: https://patents.google.com/patent/US9197254B2/en
[us11239796]: https://patents.google.com/patent/US11239796B2/en
[us10708875]: https://patents.google.com/patent/US10708875B2/en
[us9476989]: https://patents.google.com/patent/US9476989B2/en
[tr45820]: https://www.3gpp.org/ftp/Specs/archive/45_series/45.820/45820-d10.zip
[givehchian]: https://wcsng.ucsd.edu/files/sp22_paper.pdf
[albousayri]: https://arxiv.org/abs/2607.25070
[shen]: https://arxiv.org/abs/2101.01668
[xie]: https://arxiv.org/abs/2412.07269
[bednarz]: https://www.mdpi.com/1424-8220/24/4/1053
