# Channel, noise, interference and equipment impairments for received Morse (CW/MCW), with theoretical detection limits

Scope: the radio, audio and equipment channel between a Morse transmitter and a decoder, for a
narrowband signal tens of Hz wide with unit (dot) durations of 30–240 ms (5–40 WPM, PARIS,
Td = 1.2/WPM s). Human sending timing, hearing/cognition, decoder algorithms, content, datasets
and usage statistics are covered by other notes and appear here only where a channel number needs
them. Written 2026-12-17.

Labels used for every number: **[measured]**, **[derived]** (arithmetic on sourced values),
**[theoretical]** (my calculation from a stated model; see `calculations/`), **[modelled]**
(a source's model or simulator output), **[prescribed]** (a test condition, mask or rule in a
standard/regulation, not climatology), **[software]** (a parameter in simulator/decoder source
code), **[anecdotal]** (single-operator report). Source classes: P = peer-reviewed journal or
conference, Th = thesis, T = technical report, S = standard/regulation, M = trade magazine
(QST/QEX), B = book/handbook, SW = software documentation/source code, H = hobbyist web/blog/forum,
W = encyclopedia. "repo:" marks values reused from the existing Fable-5.2 research, which is cited
together with the primary source it gives; those chapters hold the detailed provenance and are
not duplicated here.

Calculation files produced for these notes (both stdlib Python, run with `python3 -I`):
[30-ook-detection-limits.py](../calculations/30-ook-detection-limits.py) with output
[30-ook-detection-limits-output.txt](../calculations/30-ook-detection-limits-output.txt)
(THEORETICAL), and [30-rbn-occupancy.py](../calculations/30-rbn-occupancy.py) with output
[30-rbn-occupancy-output.txt](../calculations/30-rbn-occupancy-output.txt) (MEASURED-data
analysis of two Reverse Beacon Network daily archives; the archives themselves are re-obtainable
and were not stored).

## 1. HF skywave: fading, Doppler, multipath, echoes and their effect on apparent mark/space durations

### Takeaway
For a CW signal of ≤ ~100 Hz bandwidth, ordinary HF multipath (0.1–3 ms, up to ~7–12 ms in
spread-F/auroral conditions) is almost always *flat* across the signal and far shorter than an
element, so skywave hurts Morse mainly through (a) amplitude fading whose time scale ranges from
seconds–minutes (QSB, 2σ Doppler spread 0.01–0.5 Hz) to tens of milliseconds (auroral/equatorial
"flutter", 10–70 Hz), (b) Doppler shift/drift of the tone (≤1 Hz normally, 2–25 Hz in disturbed
high/low-latitude events, 0.1–0.25 Hz/s during flares), and (c) *discrete* long-delay echoes —
long-path/short-path pairs (≈7–125 ms behind, depending on distance), round-the-world echoes
(≈130–140 ms) and rare long-delayed echoes (≈220 ms observed) — which are comparable to dot
lengths and duplicate or fill elements. At a fixed decision threshold, fading changes measured
mark lengths by up to about one filter rise time (theoretical: −34 % to +41 % of a dot at 40 WPM
with a 50 Hz filter for −4.4 to +12 dB level errors).

### Cited Findings
**Fading statistics and fade time scales**
- Mid-latitude one-mode/composite fading: Rician with K up to 14 dB near the MUF on one mode (moderate), Rayleigh with deciles about +5/−8 dB (adverse); two near-equal slow modes can give nulls deeper than 20 dB lasting tens of seconds; 30–60 dB amplitude swings were reported during a geomagnetic storm [measured/derived] — repo [Fable-5.2/31 parameter table](../../../highFidelity-triple_Robust_Modem/Fable-5.2/31-skywave-dispersion-midlatitude-nvis-longhaul.md) citing Balser & Smith (1962), *J. Res. NBS* 66D(6):721–730, [NBS PDF](https://nvlpubs.nist.gov/nistpubs/jres/66D/jresv66Dn6p721_A1b.pdf) [P]; ITU-R P.842-5 [S]; Luo et al. (2021) [P, DOI verified below].
- Fade duration at −10 dB derived in the repo from Doppler spread: 2–19 s mean for 2σ 0.1–0.01 Hz (moderate), 0.2–0.4 s for 1–0.5 Hz (adverse) [derived] — repo [Fable-5.2/31](../../../highFidelity-triple_Robust_Modem/Fable-5.2/31-skywave-dispersion-midlatitude-nvis-longhaul.md).
- MF night skywave: 10–30 fades per hour, single-mode σ about 3 dB; lower-decile fades 1.5–2.5 per hour with gamma-distributed durations averaging about 3 min at 539 kHz [measured, standard text] — repo [Fable-5.2/31](../../../highFidelity-triple_Robust_Modem/Fable-5.2/31-skywave-dispersion-midlatitude-nvis-longhaul.md) citing ITU-R P.1321 [S].
- Simulator ranges in the withdrawn ITU-R F.520-2 Annex 3: fade depth 2–40 dB, fade duration 0.05–1.5 s, 5–40 fades per minute; "flutter" test condition 0.5 ms / 10 Hz [prescribed] — repo [Fable-5.2/33 §B](../../../highFidelity-triple_Robust_Modem/Fable-5.2/33-hf-channel-models-and-simulators.md) citing [ITU-R F.520-2](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.520-2-199203-W!!PDF-E.pdf) [S].
- THEORETICAL fade time scales for a Rayleigh envelope with a Gaussian Doppler spectrum of 2σ width S (Rice level-crossing formula): S = 0.1 Hz → 0.05 fades/s below −10 dB, mean duration 2.1 s; S = 1 Hz → 0.51/s, 207 ms; S = 10 Hz → 5.1/s, 21 ms; S = 30 Hz → 15/s, 7 ms (and −20 dB fades 0.35/s of 29 ms at S = 2 Hz) [theoretical] — [30-ook-detection-limits-output.txt Table 6](../calculations/30-ook-detection-limits-output.txt); level-crossing theory from Rice (1945), *Bell Syst. Tech. J.* 24(1):46–156, doi:10.1002/j.1538-7305.1945.tb00453.x [P, DOI verified].

**Doppler spread and shift (values in Hz)**
- ITU-R F.1487 (05/2000) test channels, two equal Rayleigh paths, delay/2σ spread: mid-latitude quiet 0.5 ms/0.1 Hz, moderate 1 ms/0.5 Hz, disturbed 2 ms/1 Hz, disturbed NVIS 7 ms/1 Hz; high-latitude quiet 1 ms/0.5 Hz, moderate 3 ms/10 Hz, disturbed 7 ms/30 Hz; low-latitude quiet 0.5 ms/0.5 Hz, moderate 2 ms/1.5 Hz, disturbed 6 ms/10 Hz; 5 % exceedance 25 Hz and 5 ms (high latitude), 3 Hz and 4 ms (low latitude), with no data basis cited [prescribed] — repo [Fable-5.2/33 §B](../../../highFidelity-triple_Robust_Modem/Fable-5.2/33-hf-channel-models-and-simulators.md) citing [ITU-R F.1487](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I!!PDF-E.pdf) [S].
- Watterson's validation measurements on quiet mid-latitude paths: per-mode 2σ spreads 0.005–0.4 Hz, 3–4 modes, mode delays 0.25–1.1 ms, stationarity intervals 10–15 min [measured] — repo [Fable-5.2/33](../../../highFidelity-triple_Robust_Modem/Fable-5.2/33-hf-channel-models-and-simulators.md) citing Watterson, Juroshek & Bensema (1970), *IEEE Trans. Commun. Technol.* 18(6):792–803, doi:10.1109/TCOM.1970.1090438 [P, DOI verified].
- Trough-oriented UK paths (1440 and 1800 km): composite (80 %-power) Doppler-spread medians at or below 0.5 Hz resolution, 95th percentiles 1.3–2.5 Hz in most conditions, but 10–13 Hz at 10–14 MHz on winter nights at sunspot maximum (15.7 Hz in an earlier processing) [measured] — repo [Fable-5.2/31](../../../highFidelity-triple_Robust_Modem/Fable-5.2/31-skywave-dispersion-midlatitude-nvis-longhaul.md) citing Stocker & Warrington (2011), *Radio Science* 46, RS1014, doi:10.1029/2010RS004482 [P, DOI verified] and Warrington & Stocker (2003), *Radio Science* 38(5), doi:10.1029/2002RS002815 [P, DOI verified].
- High-latitude Doppler spread: moderate 0.5–2 Hz; adverse 5–16 Hz (polar-cap 95th percentiles to 13 Hz, DAMSON paths 3–16 Hz at 5 %, MITRE median 5 Hz / 90th percentile 13 Hz); worst observed 30 Hz 2σ (window-limited, NRL) and 49.5–73 Hz (80 %) at 5 % on a 194 km path with off-great-circle auroral returns (instrument-limited) [measured] — repo [Fable-5.2/32 table](../../../highFidelity-triple_Robust_Modem/Fable-5.2/32-skywave-dispersion-highlatitude-equatorial.md) citing NRL 1993 [ADA273363](https://apps.dtic.mil/sti/pdfs/ADA273363.pdf) [T], Angling (2001) Leicester PhD thesis [Th], MITRE 1994 [T].
- Low-latitude/equatorial: medians < 2 Hz by day; spread-F evenings with > 6 Hz at −10 dB on half of evenings; spectra about 20 Hz wide "not uncommon"; trans-equatorial plume spreads to about ±60 Hz at 10–15 MHz (conference slides) [measured] — repo [Fable-5.2/32](../../../highFidelity-triple_Robust_Modem/Fable-5.2/32-skywave-dispersion-highlatitude-equatorial.md) citing Fitzgerald (1999) [P], LANL 1993/1994 [T], Miller (2017) [slides, H-grade].
- Doppler shift: mid-latitude ±0.1–0.3 Hz (moderate), ±0.5–1 Hz at sunrise/eclipse, ±1.5 Hz in a moderate storm, −4 Hz at sunrise over four hops; during flares mostly < 1 Hz but ~3.4–3.9 Hz for about a minute (X1.6 flare, 3.6–7 MHz vertical) and a rate of change of about 0.1–0.25 Hz/s for tens of seconds [measured] — repo [Fable-5.2/31](../../../highFidelity-triple_Robust_Modem/Fable-5.2/31-skywave-dispersion-midlatitude-nvis-longhaul.md) citing Chum et al. (2018), *Earth Planets Space* 70:198, doi:10.1186/s40623-018-0976-4 [P, DOI verified] and Luo et al. (2021), *Ann. Geophys.* 39:657–685, doi:10.5194/angeo-39-657-2021 [P, DOI verified].
- High-latitude mean shifts: −2.3 to −4.6 Hz (NRL), MITRE 90th percentile just under 3 Hz; a single NRL event with 13–25 Hz at 16.6 MHz and simultaneous components at ±8 Hz, and a shift change of 8.7 Hz in 90 s (≈0.1 Hz/s) [measured] — repo [Fable-5.2/32](../../../highFidelity-triple_Robust_Modem/Fable-5.2/32-skywave-dispersion-highlatitude-equatorial.md) citing NRL 1993 [T].

**Multipath delay spread and frequency selectivity**
- One-hop oblique 1000–2500 km: 0.25–1.1 ms (moderate), 1–3 ms 95th percentiles (up to 3.6 ms); NVIS 0.3 ms mean, 1.9–2.9 ms second echoes, up to 3.8 ms measured and about 10 ms in one night-time case; 12,700 km paths 0.2–1 ms by day and 1.5–2.5 ms at night [measured] — repo [Fable-5.2/31](../../../highFidelity-triple_Robust_Modem/Fable-5.2/31-skywave-dispersion-midlatitude-nvis-longhaul.md).
- High-latitude delay spread: ≤ 1.5 ms (moderate), 3–6 ms (adverse), 7–12 ms worst (Harstad–Kiruna 7.3–11.4 ms at 5 %, against a 12.5 ms window); repo derives two-ray notch spacings of 91–143 Hz for 7–11 ms, i.e. one to three notches inside 225 Hz [measured/derived] — repo [Fable-5.2/32](../../../highFidelity-triple_Robust_Modem/Fable-5.2/32-skywave-dispersion-highlatitude-equatorial.md).
- Amplitude statistics in disturbed high-latitude channels: specular components plus scatter 30–55 dB down, or scatter only; no measured amplitude distributions were found by the repo [measured/negative] — repo [Fable-5.2/32](../../../highFidelity-triple_Robust_Modem/Fable-5.2/32-skywave-dispersion-highlatitude-equatorial.md).

**Long-path/short-path, round-the-world and long-delayed echoes**
- 28 MHz recordings of a CW station (22 Dec 2013, 11:00 UTC, SFU 144, Kp 1): long-path echo about 130–140 ms after the short-path signal and only about 3 dB weaker, plus a further "LP+1" echo at about 270 ms another ~3 dB down; the author attributes the low loss to ionospheric ducting; the literature round-the-world delay quoted there is up to 138 ms versus 133 ms for the vacuum circumference [measured, single-station] — [Egano (IK3XTV), "A Study of Long Path Echoes", QEX Nov/Dec 2016](https://www.qsl.net/ik3xtv/ARCHIVIO/QEX%20JanFeb%202017%20Article%20%20a%20study%20of%20long%20path%20echoes.pdf) [M].
- 80 m (3.530 MHz) QSK observation during a contest, 16 Feb 2008 ~0300 UTC: echoes of the operator's own CW returned 214–219 ms later (219–224 ms after correcting for 4.7 ms QSK delay), peaking near S9, sometimes split, drifting 10–20 Hz higher for a few minutes, fading out after ~45 min; none on 160/40 m; attributed by the author to a magnetospheric duct [measured, anecdotal single event] — [Codella (W2PA), "80m Echo Observations", 2009](https://sites.google.com/site/radiow2pa/Home/articles/80m-echo-observations) [H].
- THEORETICAL long-path-minus-short-path delay, taking a 138 ms round-the-world group delay: short-path 2,000 km → 124 ms; 5,000 km → 104 ms; 10,000 km → 69 ms; 15,000 km → 35 ms; 19,000 km → 7 ms; i.e. 2.1 dots at 20 WPM (4.1 at 40 WPM) for 2,000 km and ~1.2 dots at 20 WPM for 10,000 km [theoretical] — [30-ook-detection-limits-output.txt Table 8](../calculations/30-ook-detection-limits-output.txt).

**Keying-edge visibility at a threshold (measured illustration)**
- With 5 ms shaped keying at 46 baud (≈20 ms elements), the measured dot length depends on where the envelope is sliced: about 15 ms dot / 25 ms space at 1 dB down, 18/22 ms at 3 dB down, equal at 6 dB down; the author recommends 5–7 ms (10–90 %) rise/decay [measured] — [Grammer (W1DF), "Why Key Clicks?", QST Oct 1966 (RF Cafe reprint)](https://rfcafe.com/references/qst/why-key-clicks-october-1966-qst.htm) [M].

### Inferences
- Coherence bandwidth versus signal width: with delay spread τ, two-ray notches are ~1/τ apart; for τ ≤ 3 ms (nearly all mid-latitude and most other conditions) notches are ≥ 330 Hz apart, wider than a CW signal (≈50–170 Hz necessary bandwidth at 20–40 WPM, Table 1 of the calculation output), so frequency-selective fading across a CW signal is rare; it becomes relevant only for the 7–12 ms high-latitude/spread-F tails and for tens-of-ms echoes [derived].
- Fast fading meets Morse timing at roughly S ≥ 5–10 Hz: at S = 10 Hz, −10 dB fades of ~21 ms arrive ~5 times per second, comparable to a 30 ms dot at 40 WPM; dots can disappear or be split, and a threshold-based decoder sees spurious short spaces inside dashes. At S = 30 Hz the envelope is chopped every few ms and the tone sounds rough ("flutter"); energy integration over an element then acts like time diversity (the element contains several independent fades), so an energy/matched detector degrades less than a sample-and-threshold decoder [derived/theoretical].
- Slow QSB (S ≤ 0.5 Hz) causes whole characters or words to fade (mean −10 dB fades of 0.4–2 s against a 3 s 20-WPM word); it mainly defeats fixed thresholds and fixed AGC assumptions, not element integration [derived].
- Long-path/short-path echoes at 35–125 ms and LP ≈ SP amplitude (IK3XTV: 3 dB) are the skywave impairment most specific to Morse: each element is repeated ~1–4 dots later; spaces fill and dots merge into dashes. A decoder that estimates the channel impulse response (two taps at known Δ) could in principle exploit rather than suffer the echo; I found no Morse-decoder literature evaluating that [inference].
- Doppler shift drift of 0.1–0.25 Hz/s (flares) or a few Hz offset is negligible for 50–500 Hz filters but matters for very narrow (≤ 10 Hz) coherent/FFT-bin detection at slow speeds [derived].

### Gaps
- No source found that measures Morse-specific mark/space distortion on real HF skywave (e.g., histograms of received dot lengths versus fading); all mark/space effects here are derived or theoretical.
- No HF ionospheric scintillation statistics specific to narrowband CW were accessed (equatorial VHF/UHF scintillation for satellites also not accessed; see question 7).
- Stocker, Warrington & Siddle (2013) values are quoted here only through the repo table. *Correction (2026-12-17, synthesis check):* an earlier version of this note said repo chapter 32's DOI for this paper did not resolve. That was a transcription error in this note (prefix 10.1029 instead of 10.1002). Chapter 32 cites [10.1002/2013RS005264](https://doi.org/10.1002/2013RS005264), which resolves; Crossref gives *Radio Science* 48, 638–645.
- The famous 1928 round-the-world echo measurement (Nature) was identified only as a search result and not opened; the 138 ms value is quoted via IK3XTV.

## 2. Noise: atmospheric (QRN), static crashes, man-made noise, non-Gaussian statistics and their effect on on/off detection

### Takeaway
External noise, not receiver noise, sets the floor at MF/HF, and its level spans tens of dB by
site, time and frequency (ITU-R P.372). In a CW-like bandwidth (≈250 Hz) atmospheric and
man-made noise is moderately impulsive (Vd ≈ 1.5–4 dB moderate, 4–7 dB adverse, 8–11 dB worst),
becoming nearly Gaussian (Vd ≈ 1.1–4.6 dB extrapolated) at ~1 Hz bandwidths. Local
thunderstorms are excluded from P.372 maps; a flash produces a cluster of impulses spread over
about a second, so in a CW receiver a "static crash" is a burst lasting a fraction of a second to
seconds that can mimic marks, capture AGC and hide several elements. Man-made noise has strong
mains-periodic (20 ms at 50 Hz) structure. For on/off detection, impulses mostly generate false
marks (space→mark errors) and AGC/threshold disturbances; robust (clipped/median/blanked)
statistics help more than linear averaging.

### Cited Findings
- P.372 noise levels (lossless short vertical; N0 = Fa − 174 dBm/Hz): at 10 MHz Fa ≈ 34–41 dB in quiet rural–rural winter day, 45–50 dB residential–city or summer-night atmospheric, 57–60 dB tropical-night/city upper decile; at 1 MHz night 60–65 dB mid-latitude winter evening up to ≥ 100 dB median in tropical centres; at 30 MHz 18–20 dB galactic-limited up to 36–50 dB city [standard model; derived] — repo [Fable-5.2/50 parameter table](../../../highFidelity-triple_Robust_Modem/Fable-5.2/50-noise-and-interference-mf-hf.md) citing [Rec. ITU-R P.372-18](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.372-18-202609-I!!PDF-E.pdf) [S].
- Amplitude-probability distributions as a function of Vd (port of NTIA 85-173 APD algorithm): for Vd = 1.05 dB (Gaussian) the envelope exceeds rms + 10 dB with probability 4.5×10⁻⁵; for Vd = 5.7 dB, 1.6×10⁻²; for Vd = 10 dB, 1.2×10⁻² (and rms + 20 dB 1.5×10⁻³); at Vd 6–10 dB most noise power arrives in 1–2 % of the time and the envelope is 11–18 dB below rms half the time [derived from model] — repo [Fable-5.2/50 §5](../../../highFidelity-triple_Robust_Modem/Fable-5.2/50-noise-and-interference-mf-hf.md) citing Spaulding & Washburn, [NTIA Report 85-173 (1985)](https://its.ntia.gov/publications/download/85-173.pdf) [T].
- Vd by bandwidth (repo's application of the P.372 bandwidth-conversion formula): 10 MHz any time block 4.3 dB in 250 Hz, 5.8 dB in 3 kHz, ≈1.1 dB near 1 Hz; 1 MHz summer afternoon (median) 8.4 dB in 250 Hz, 10.8 dB in 3 kHz, ≈3.1 dB near 1 Hz (+1σ: 11.3, 14.3, 4.6 dB); the sub-200-Hz values are extrapolated beyond the data [derived] — repo [Fable-5.2/50 §5](../../../highFidelity-triple_Robust_Modem/Fable-5.2/50-noise-and-interference-mf-hf.md); original narrowband APDs measured at 0.64–10 000 Hz bandwidths in Spaulding, Roubique & Crichlow (1962), [J. Res. NBS 66D](https://nvlpubs.nist.gov/nistpubs/jres/66D/jresv66Dn6p713_A1b.pdf) [P], whose authors doubted their bandwidth-transform validation.
- Man-made noise (US, 1966–71, 4 kHz/10 kHz bandwidths): median Vd 2.5–3.2 dB rural/residential at 1 MHz, 4.6–6.0 dB business at 10 MHz; lower part of every APD Rayleigh with pulses superimposed; envelopes uncorrelated below ~100 ms in most samples but high-threshold pulse spacings not Poisson; power-line noise (250 kV line at 0.5 MHz) equals typical ambient at ~290–350 m, worst at the start of rain after dry dusty periods [measured] — repo [Fable-5.2/50 §5–6, §10](../../../highFidelity-triple_Robust_Modem/Fable-5.2/50-noise-and-interference-mf-hf.md) citing Spaulding & Disney, [OT Report 74-38 (1974)](https://its.ntia.gov/publications/download/OT-74-38.pdf) [T].
- ITU-R SM.2155 HF man-made noise examples: dominant 20 ms (50 Hz mains) repetition; total burst time 0.63 % in a "typical" record and 10.49 % in another (20 kHz measurement) [measured, standard report] — repo [Fable-5.2/50 §6](../../../highFidelity-triple_Robust_Modem/Fable-5.2/50-noise-and-interference-mf-hf.md) citing [Rep. ITU-R SM.2155](https://www.itu.int/dms_pub/itu-r/opb/rep/R-REP-SM.2155-2009-PDF-E.pdf) [S].
- Local thunderstorms are excluded from the P.372 maps; the nearest documented bound is the 0.5 %-of-hours curve (101 dB at 1 MHz, 41 dB at 10 MHz) plus the upper decile; no verified near-storm HF spectral densities were obtained [standard; negative] — repo [Fable-5.2/50 §10](../../../highFidelity-triple_Robust_Modem/Fable-5.2/50-noise-and-interference-mf-hf.md).
- A representative cloud-to-ground flash at 3–300 MHz radiates a sequence of many discrete impulses spread over about a second, most probably from intracloud processes; separate VLF work found clustered (not Poisson) sferic arrivals and bursts lasting hundreds of ms to 3 s [measured] — repo [Fable-5.2/50 §6](../../../highFidelity-triple_Robust_Modem/Fable-5.2/50-noise-and-interference-mf-hf.md) citing Le Vine, [NASA TM-87788 (1986)](https://ntrs.nasa.gov/api/citations/19870001225/downloads/19870001225.pdf) [T]; Chrissan et al. (2003), Marshall et al. (2007) [P, via repo].
- Global lightning occurs at an average of 44 ± 5 flashes per second (intracloud plus cloud-to-ground), from Optical Transient Detector data [measured] — [Christian et al. (2003), J. Geophys. Res. 108(D1), doi:10.1029/2002JD002347](https://doi.org/10.1029/2002JD002347) [P, DOI and abstract verified via Crossref].
- An NTIA HF noise simulator used impulsive noise with Vd 7.2 dB in 2.7 kHz; a MITRE/NTIA analysis of wideband HF records found burst (not uniform) impulse arrivals with ~450–550 µs burst spacing in one man-made case [measured/modelled] — repo [Fable-5.2/33](../../../highFidelity-triple_Robust_Modem/Fable-5.2/33-hf-channel-models-and-simulators.md) and [Fable-5.2/50 §6](../../../highFidelity-triple_Robust_Modem/Fable-5.2/50-noise-and-interference-mf-hf.md) citing Lemmon & Behm, NTIA 91-277 / 93-293 [T].
- A local photovoltaic installation raised the noise ≈ 30 dB over rural (≈56 dB Fa) between 0800 and 1600 UTC below 5 MHz and at 18–30 MHz (single example); the site-to-site spread of man-made noise is ±6–8 dB decile, with single sites ≥ 20 dB above median [measured; single example] — repo [Fable-5.2/50 table](../../../highFidelity-triple_Robust_Modem/Fable-5.2/50-noise-and-interference-mf-hf.md).
- A widely used CW contest trainer models atmospheric noise as (i) a background where each audio sample (11,025 Hz rate) has a 1 % chance of being replaced by a uniform impulse 60× the Gaussian-noise amplitude scale and (ii) occasional bursts (1 % chance per audio block) lasting a random time up to about 1 s with amplitudes spread over a 40 dB range [software] — [VE3NEA Morse Runner source, Contest.pas / QrnStn.pas](https://github.com/VE3NEA/MorseRunner) [SW].
- Optimum reception theory for impulsive (Middleton Class A/B) interference shows large gains of nonlinear (locally optimum, clipping/blanking-like) detectors over linear ones in highly impulsive noise [theoretical, peer-reviewed] — [Spaulding & Middleton (1977), IEEE Trans. Commun. 25(9):910–923, doi:10.1109/TCOM.1977.1093943](https://doi.org/10.1109/TCOM.1977.1093943) [P, DOI verified; coherent-detection part I only, not re-read here].

### Inferences
- In a 50–250 Hz CW filter, an impulse of a few µs is stretched to the filter's impulse response (≈4–20 ms for 250–50 Hz) — the same order as a dot at 30–40 WPM — so each strong impulse looks like a short, spectrally matched "dit" at the tone frequency; clusters within a lightning flash (spread over ~1 s) look like bursts of marks [derived].
- For OOK the error asymmetry matters: impulsive noise mainly causes false marks during spaces; Gaussian noise with fading mainly causes missed marks. A Gaussian-noise threshold optimum (Table 2/3 of the calculation) is therefore optimistic for space decisions when Vd in the detection bandwidth is ≥ 4 dB [inference].
- Because Vd falls toward 1 dB as bandwidth decreases, an envelope detector integrating over a dot (≈1/Td ≈ 4–33 Hz) sees much more Gaussian-like noise than a wide (2.5 kHz) front end; but strong bursts still exceed it. Blanking/clipping before narrowband filtering (so the impulse energy is removed before it spreads) is the theoretically preferred order — consistent with nonlinear-detector theory [inference; not tested here].
- The global 44 flashes/s figure does not translate into a local crash rate; what matters is distance to active cells (local storms are explicitly outside P.372) [inference].

### Gaps
- No measured statistics of static-crash rate or duration as seen in a CW (50–500 Hz) receiver near storms were found; no quantitative OOK/Morse error rates in measured atmospheric noise were accessed (the classic Akima/Spaulding digital-performance-in-atmospheric-noise reports were not located because the web-search budget ran out).
- Quantitative LED-lighting, switch-mode-supply and PLC/VDSL noise levels at HF were not obtained from primary sources: an Ofcom-hosted RSGB VDSL survey reporting a ~15 dB step rise in the 3.6–3.8 MHz noise floor appeared only as a search snippet; the Ofcom analysis PDF URL returned HTML, not the report. P.372 man-made curves and the repo's single PV example remain the quantitative anchors.
- Precipitation static and corona on receiving antennas: no source (also a repo gap).
- Possible repo inconsistency: Fable-5.2/50 §6 states that a 250 Hz filter has an impulse response of about 0.25 s; for a 250 Hz bandwidth the response length is of order 1/B ≈ 4 ms. The sentence may refer to a different bandwidth; it should be checked in that chapter (not edited here).

## 3. Interference (QRM): contest/pileup density, adjacent and co-channel CW, digital modes, broadcast, OTH radar, intentional interference

### Takeaway
Measured RBN data for the 2023 CQ WW DX CW contest show that a single well-equipped skimmer
decoded 150–176 distinct CQ-calling CW stations in a 10-minute window spread over 59–72 kHz
(2.4–2.6 per kHz; 3.4–4.0 per kHz in the densest 5 kHz), with nearest-neighbour spacings of
median 300–400 Hz and 12–22 % of neighbours within 200 Hz; the worldwide union of 220 skimmers
reached 8.9–11 distinct runners per kHz per 10 minutes, with up to 22–29 in a single 1 kHz bin.
These are lower bounds (search-and-pounce callers and pileup callers are not spotted). Non-CW
interference includes FT8/FT4 (50/83 Hz wide), broadcast carriers, OTH radars (10–81 sweeps/s,
12–360 kHz wide) and swept oceanographic radars/sounders that cross a CW filter in milliseconds
once per sweep.

### Cited Findings
**Contest density from RBN (my analysis)**
- CQ WW DX CW 2023, Saturday 25 Nov 2023 (UTC day): 5,094,788 CW spots (59 spots/s mean), 38,176 distinct spotted stations, 220 skimmers; non-contest Wednesday 22 Nov 2023: 419,000 spots (4.8/s), 10,202 stations, 212 skimmers [measured] — [30-rbn-occupancy-output.txt](../calculations/30-rbn-occupancy-output.txt) from [RBN daily archives](https://data.reversebeacon.net/rbn_history/) [data].
- Single-skimmer busiest 10-min windows, contest day: 80 m 176 calls over 72.4 kHz (2.4/kHz; densest 5 kHz 4.0/kHz); 40 m 150 calls over 58.8 kHz (2.6/kHz; 3.6/kHz); 20 m 176 over 69.1 kHz (2.5/kHz; 3.8/kHz); 15 m 165 over 69.0 kHz (2.4/kHz; 3.4/kHz). Non-contest day: 0.9–1.7 per kHz over 21–56 kHz spans (densest 5 kHz 2.0–2.8/kHz) [measured] — [30-rbn-occupancy-output.txt](../calculations/30-rbn-occupancy-output.txt).
- Nearest-neighbour frequency spacing between spotted calls (single skimmer, busiest window), contest: medians 300–400 Hz, 10th percentiles 100–200 Hz (0 Hz occurs on 15 m, i.e. same 0.1 kHz report), 12–22 % ≤ 200 Hz, 76–85 % ≤ 500 Hz; non-contest: medians 500 Hz, 2–17 % ≤ 200 Hz, 52–66 % ≤ 500 Hz. RBN frequencies are quantised to 100 Hz [measured] — [30-rbn-occupancy-output.txt](../calculations/30-rbn-occupancy-output.txt).
- Global union over all skimmers, busiest 10-min window: 40 m 659 distinct calls in 60 kHz (11.0/kHz), busiest 1 kHz bins 29, 25, 23 calls; 20 m 620 in 70 kHz (8.9/kHz); 80 m 473 in 100 kHz (4.7/kHz) [measured] — [30-rbn-occupancy-output.txt](../calculations/30-rbn-occupancy-output.txt).
- Reported CW speeds: contest day median 31 WPM (p5 25, p95 38, p99 41); non-contest median 25 WPM (p5 14, p95 38) [measured, skimmer-estimated] — [30-rbn-occupancy-output.txt](../calculations/30-rbn-occupancy-output.txt). Earlier RBN averages: 30.6 WPM (CQ WW CW 2013), 30.8 (2014), 29.6–30.1 WPM (ARRL DX CW 2014–15); CQ WW CW total spots 3.16 M (2012), 5.74 M (2013), 6.20 M (2014, 35.9/s over the 48 h contest) [measured] — [N6TV (presenter; name not given on slides), "CW and RTTY Skimmer and the Reverse Beacon Network", Dayton Hamvention 2015 slides](https://www.kkn.net/~n6tv/N6TV_Dayton_2015_CW_Skimmer.pdf) [H].
- CW Skimmer's author stated that its SNR estimate remains correct at densities up to 10 stations per kHz with average SNRs of at least 60 dB [anecdotal developer statement] — [VE3NEA via N4ZR, RBN blog, 5 Mar 2014](https://reversebeacon.blogspot.com/2014/03/understanding-signal-to-noise-ratio-snr.html) [H].

**Pileups and simulated QRM**
- Morse Runner (a widely used CW contest/pileup trainer) places callers' pitches with a Gaussian of σ = 150 Hz clipped at ±300 Hz around zero beat, callers' speeds at 50–100 % of the user's speed, and QRM stations at 30–49 WPM with amplitudes spread 5000–30000 (arbitrary units) [software] — [VE3NEA Morse Runner source: QrmStn.pas, DxStn.pas, DxOper.pas, RndFunc.pas](https://github.com/VE3NEA/MorseRunner) [SW].

**Other interferers**
- FT8: 8-GFSK, 6.25 Bd, 50 Hz wide, 12.6 s in 15 s cycles; FT4: 83.3 Hz, 5.04 s in 7.5 s; WSPR 4-FSK in 2-min cycles [standard software documentation] — repo [Fable-5.2/50 §8](../../../highFidelity-triple_Robust_Modem/Fable-5.2/50-noise-and-interference-mf-hf.md) citing WSJT-X 2.6.1 user guide [SW].
- Oceanographic (CODAR-type) radars: linear FM sweeps of 25.6 kHz in 1 s at 4.53 MHz to 101 kHz in 0.5 s at 24.65 MHz, 50 % gating; derived crossing time of a 250 Hz filter ≈ 9.8 ms once per second at 4.5 MHz; chirp ionosondes at 100 kHz/s cross 250 Hz in 2.5 ms [prescribed/derived] — repo [Fable-5.2/50 §8](../../../highFidelity-triple_Robust_Modem/Fable-5.2/50-noise-and-interference-mf-hf.md) citing [Rec. ITU-R M.1874-1](https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1874-1-201302-I!!PDF-E.pdf) [S].
- OTH radars in amateur bands reported by the IARU Region 1 Monitoring System: Russian "Contayner" 40 sweeps/s, FM-on-pulse, 12 kHz wide on 7, 10, 14 and 18 MHz allocations; a northern Iranian OTHR 81 sweeps/s, AM-on-pulse, 44 kHz wide on 6.078–7.022 MHz (Nov 2019) [measured, monitoring reports] — [ARRL News, 12 Nov 2019](https://www.arrl.org/news/russian-oth-radar-now-reported-to-be-everywhere) [M/H].
- Wideband (probably Chinese) OTH radars at about 10 sweeps/s up to 160 kHz wide, with signals up to 360 kHz reported in Nov 2021; nearly 800 OTH-radar observations in Nov 2021 and > 4,500 reports that year (duplicates likely) [measured, monitoring reports] — [ARRL News, 15 Dec 2021](https://www.arrl.org/news/observations-of-over-the-horizon-radar-interference-in-ham-bands-top-all-others) [M/H].
- HF broadcast co-channel protection ratio 40 dB for excellent quality (26–30 dB used in plans); MF broadcast night co-channel carriers 42–57 dBµV/m median from 100 kW at 1000–2000 km [standard; derived] — repo [Fable-5.2/50 §8–9](../../../highFidelity-triple_Robust_Modem/Fable-5.2/50-noise-and-interference-mf-hf.md).
- 3 kHz HF channel availability (Belgium, Nov 2014, > 10 dB above floor): 0.68 on average at 2–9 MHz, 0.85 at 10–15 MHz, 0.96 at 16–29 MHz [measured, 3 kHz statistic] — repo [Fable-5.2/50 §8](../../../highFidelity-triple_Robust_Modem/Fable-5.2/50-noise-and-interference-mf-hf.md) citing Furman, Nieto & Batts (2015) [H/T].

### Inferences
- With contest spacings of median 300–400 Hz and 10–20 % within 200 Hz, a 500 Hz receiver filter centred on a target almost always contains one or more other CW signals; a 100–200 Hz filter still contains a neighbour in roughly 10–20 % of cases, and zero-beat pileup callers (σ ≈ 150 Hz in the trainer model) cannot be separated by filtering at all. Separation must use frequency (sub-100 Hz), timing (keying asynchrony), amplitude and speed differences [derived].
- The single-skimmer densities (2.4–4 per kHz) are the realistic "what one receiver hears" figures; the global 9–11 per kHz numbers show that in a band-wide contest the spectrum is essentially continuously occupied for a wideband (SDR) decoder [inference].
- A swept radar or sounder crossing a 250 Hz CW filter in 2.5–10 ms produces a periodic click-like burst (once per sweep period: 12–100 ms for 10–81 sweeps/s if the sweep repeats over the same frequency) — similar to impulsive noise but periodic, which a decoder could model and gate [derived].

### Gaps
- No direct measurement of pileup structure (number of simultaneous callers, their frequency spread and level spread around a DXpedition's listening frequency) was found; the only quantitative description is the Morse Runner model (software assumption, not data).
- RBN occupancy excludes non-CQ stations and is affected by each skimmer's re-spot interval (spot de-duplication), so the counts are lower bounds; a per-second occupancy of the audio passband at one receiver would need raw I/Q recordings, which were not analysed.
- Intentional interference (jamming, deliberate QRM) against CW: no quantitative source was found; the Dec 2021 ARRL item mentions only unrelated broadcast nuisances on 7050/7055 kHz.
- The web-search budget was exhausted before additional searches on adjacent-channel CW key-click interference measurements and digital-mode occupancy of CW segments could be made.

## 4. Transmitter artifacts: key clicks, chirp, drift, hum/ripple, backwave, poor keying envelopes

### Takeaway
Keying envelope shape and rise time set the occupied bandwidth: 5–7 ms (10–90 %) shaped edges were
recommended in 1966 and remain the reference; a 2026 ARRL benchmark requires keying sidebands
below −20/−40/−60 dBc at 180/300/675 Hz from the carrier at 40 WPM. Real equipment still includes
hard keying (0.8 ms rise measured in a 2024 review) and asymmetric on/off delays that shorten or
lengthen the first element by milliseconds. Chirp, hum/ripple, backwave and parasitic
oscillation are well-known qualitatively but I found no current quantitative measurement
series; frequency drift is bounded by oscillator classes (≤ 1 ppm warmed TCXO; 20–100 ppm
uncalibrated; ARDF transmitters allowed 50 ppm).

### Cited Findings
- Keying bandwidth rule of thumb ≈ 1/(2 × rise time) for the keying (baseband) bandwidth; RF bandwidth twice that; with ~5 ms shaping at 46 baud the 3rd and 5th keying harmonics were about 20 and 28 dB down (30 dB with 7 ms), while unshaped keying left odd harmonics above −40 dB over ±450 Hz; recommended rise/decay 5–7 ms [measured, historical] — [Grammer (W1DF), QST Oct 1966](https://rfcafe.com/references/qst/why-key-clicks-october-1966-qst.htm) [M].
- Necessary bandwidth for A1A Morse: Bn = B·K with B in baud, K = 3 (non-fading) or 5 (fading); example 25 WPM, B = 20 Bd, K = 5 → 100 Hz ("100HA1A"); for tone-keyed MCW (A2A) Bn = BK + 2M, e.g. 1000 Hz tone → 2.1 kHz ("2K10A2A") [prescribed] — [47 CFR § 2.202 (Cornell LII copy)](https://www.law.cornell.edu/cfr/text/47/2.202) [S] (the same formulae are in ITU-R SM.1138, not accessed directly).
- ARRL Clean Signal Initiative CW benchmark: the transmitter output must stay under a mask of −20 dBc at 180 Hz, −40 dBc at 300 Hz and −60 dBc at 675 Hz from the carrier, at full power, keyed at 40 WPM with QSK, at every rise-time setting and on every band; QST Product Reviews use it from April 2026 [prescribed benchmark, not regulation] — [Spatta (W1GKS), "The Launch of the Clean Signal Initiative", QST April 2026](https://www.arrl.org/files/file/QST%20Binaries/April%202026/Spatta%20Clean%20Signal%20Initiative.pdf) [M].
- ARRL Lab keying-waveform example (PreppComm MMX, 2 W, 14 MHz, 60 WPM equivalent external keying): first-dit rise 0.8 ms and fall 4 ms; on-delay 1.5 ms and off-delay 3.6 ms for the first dit (2.6 ms for the second); keying-sideband display with 10 Hz RBW [measured] — [Danzer (N1II), Product Review, QST March 2024 pp. 42–44](https://www.arrl.org/files/file/ProductReviewsForDeb/2024/pr032024.pdf) [M].
- Simulation by an amateur: lengthening rise/fall from 2 ms to 8 ms lowered keying sidebands by about 11 dB at 500 Hz offset and narrowed the −60 dBc bandwidth from about 640 Hz to 420 Hz (sigmoid envelope); keying speed not stated [modelled] — [Lorona (W6LX), Elecraft list, 9 Jun 2020](https://mail-archive.com/elecraft@mailman.qth.net/msg241047.html) [H].
- Envelope shape matters beyond rise time: a raised-cosine edge approaches minimum occupied bandwidth, an RC (exponential) edge has abrupt slope changes that create unnecessary sidebands, and transmitter ALC can shorten effective rise time (fast attack, slow decay) [qualitative engineering] — [Smith (KF6DX), "CW bandwidth" web article, 2003](https://www.qsl.net/n5na/pages/cwbandwidth1/cwbandwidth1.html) [H].
- A contest simulator keys with a Blackman–Harris step-response envelope of 5 ms rise time [software] — [VE3NEA Morse Runner, MorseKey.pas](https://github.com/VE3NEA/MorseRunner) [SW].
- Frequency references: warmed TCXO/transceiver specifications 0.5–1.2 ppm; uncalibrated crystal or sound card 20–100 ppm; a VHF/UHF transceiver from cold drifted ~3×10⁻⁸ within 10 min; some transmitters cannot retune while transmitting; 1 Hz CAT steps typical, 10 Hz on some radios [measured/specified] — repo [Fable-5.2/55 table and §D](../../../highFidelity-triple_Robust_Modem/Fable-5.2/55-equipment-and-front-end-effects.md) (primary sources listed there).
- Transmit power sag/heating under continuous key-down: an amplifier heatsink rose 27 → 55 °C in 10 min; a 5.7 GHz transverter sagged from 2 W to 1.85 W in 10–15 s [measured] — repo [Fable-5.2/55 §D](../../../highFidelity-triple_Robust_Modem/Fable-5.2/55-equipment-and-front-end-effects.md).
- ARDF competition transmitters need only 50 ppm frequency stability (3.5 MHz A1A, 1–5 W; 144 MHz A2A, 0.25–1 W ERP) [prescribed] — [IARU Region 1 ARDF Rules Part B, 2025](https://www.iaru-r1.org/wp-content/uploads/2025/01/ARDF-Rules_B_2025.pdf) [S].

### Inferences
- At 40 WPM a CW signal needs only ≈100–170 Hz (3B–5B) for intelligibility, but hard keying (≈1 ms edges) spreads −40 dBc sidebands over ±several hundred Hz; in a contest with 300–400 Hz median spacing (question 3) neighbours' clicks therefore fall inside a target's 100–500 Hz filter as short impulses synchronous with the *neighbour's* keying edges — a structured, predictable interference [derived].
- On/off delay asymmetry (e.g., 1.5 ms on vs 3.6 ms off) lengthens marks by ~2 ms; at 60 WPM (20 ms dots) that is 10 %, at 20 WPM 3 %. First-element truncation in QSK/amplifier sequencing is a known transmitter-side source of a "short first dit" [derived].
- 50 ppm ARDF stability allows a 144 MHz fox to be up to ±7.2 kHz off nominal and to drift with temperature, so an MCW decoder for ARDF must search kHz, not Hz [derived].
- Chirp (frequency pull at key-down) acts on a narrow filter like a short off-tune excursion at the start of each mark: the mark's leading edge is attenuated (shortened) by an amount depending on chirp magnitude relative to filter width; no numbers could be attached [inference].

### Gaps
- Chirp: no quantitative measurement (Hz, settling time) of modern or vintage transmitter chirp was found before the search budget ran out; RST "T"-scale descriptors (hum, ripple, chirp, clicks) were not retrieved (the ARRL RST page URL tried returned "page not found").
- Hum/ripple modulation depth, backwave level (key-up carrier leakage, e.g. in transverters), and parasitic oscillation during keying: no quantitative sources found.
- Elecraft K3's 5 ms raised-cosine keying was seen only in a search snippet and is not used as a finding.
- ITU-R SM.328 (spectra and bandwidth of emissions, keying build-up time) and SM.1138 themselves were not accessed; the FCC copy of the SM.1138 formulae was used.

## 5. Receiver artifacts: AGC, narrow-filter ringing, noise blankers, pitch offsets, SDR/WebSDR/KiwiSDR audio and remote codecs

### Takeaway
Receivers reshape the keying envelope: a narrow filter's rise/decay time (≈0.68/B for a Gaussian
filter: 14 ms at 50 Hz, 7 ms at 100 Hz, 2.7 ms at 250 Hz) changes measured mark lengths by up to
± one rise time when the level differs from what the threshold assumes; AGC with ~10–30 ms
attack and 25 ms–1.2 s release, or capture by impulses, modulates both signal and noise between
and after elements; network SDRs add seconds of latency and (KiwiSDR) 4-bit IMA-ADPCM audio
compression by default. Pitch/BFO offset is arbitrary (decoders must search it).

### Cited Findings
- AGC standards: non-data attack ≤ 30 ms, release 800–1200 ms; data-service attack ≤ 10 ms, release ≤ 25 ms; audio constant within 3 dB from −103 to +13 dBm [prescribed] — repo [Fable-5.2/55 §C2](../../../highFidelity-triple_Robust_Modem/Fable-5.2/55-equipment-and-front-end-effects.md) citing [MIL-STD-188-141B §5.4.3](https://hflink.com/standards/ALE_standard_188_141B.pdf) [S].
- Measured AGC behaviour: IC-7300 thresholds −99 dBm (preamp off) to −109 dBm; recovery about 100 ms after 16 V-peak 12.5–100 ns pulses at 600 ms spacing with AGC FAST; a DSP transceiver's decay ~5 dB/s SLOW and "many hundreds of dB/s" FAST; an impulse "capturing" the AGC is described as a common DSP design flaw; one author argues for AGC off with fixed gain for weak-signal work [measured/opinion] — repo [Fable-5.2/55 §C2](../../../highFidelity-triple_Robust_Modem/Fable-5.2/55-equipment-and-front-end-effects.md) citing [AB4OJ IC-7300 report](https://www.qsl.net/ab4oj/icom/ic7300/7300notes.pdf), [KF6DX digital AGC](https://www.qsl.net/n5na/pages/digitalagc/digitalagc.html), [SM5BSZ AGC](https://sm5bsz.com/lir/agc/agc.htm), DCC 2018 proceedings [H/M].
- A contest simulator applies AGC with 5 ms attack and 5 ms hold after a 3-pass moving-average receive filter whose length is 0.7·fs/BW [software] — [VE3NEA Morse Runner, Contest.pas](https://github.com/VE3NEA/MorseRunner) [SW].
- Narrow-filter transient: with a 250 Hz crystal IF filter the audio mute after key-up had to be 27 ms instead of 10 ms for a 2.5 kHz filter; the author measured that transients took about 17 ms longer to die out with the 250 Hz filter [measured, single station] — [Hansen (VE7CA), "Perfecting a QSK System", QEX Mar/Apr 2006](https://www.qsl.net/ve7ca/HBR/HBR200/Perf_QSK_QEX_Mar06.pdf) [M].
- Group delay: a forum recollection of manufacturer graphs for a 500 Hz 8-pole crystal filter gives ~2 ms mid-band rising to ~4 ms near the edges; the repo's Butterworth estimate is 3.3 ms mid-band; linear-phase SDR filters add latency but no delay distortion; a sharp-filter DSP radio showed 165 ms receive processing delay [measured/derived/anecdotal] — repo [Fable-5.2/55 §C1 and latency table](../../../highFidelity-triple_Robust_Modem/Fable-5.2/55-equipment-and-front-end-effects.md).
- THEORETICAL filter effect on mark length (rectangular keyed envelope, no noise, fixed threshold at 0.5 of nominal amplitude, signal scaled by g): Gaussian 50 Hz filter, 40 WPM: apparent dot = 0.66 Td at g = 0.6 (−4.4 dB), 0.89 Td at g = 0.8, 1.24 Td at g = 2, 1.41 Td at g = 4 (+12 dB); at 20 WPM 0.83–1.20 Td; 100 Hz at 40 WPM 0.83–1.20 Td; 250 Hz at 40 WPM 0.93–1.08 Td; ideal brick-wall filters are slightly worse (0.63–1.47 Td for 50 Hz at 40 WPM) and overshoot 4–11 % (Gibbs ringing) but did not split marks at θ = 0.5 [theoretical] — [30-ook-detection-limits-output.txt Table 5](../calculations/30-ook-detection-limits-output.txt).
- Noise blankers/NR: DSP blankers use ~1 ms delay lines; analogue gating modulates strong neighbours; measured "noise reduction" ~11.5–13 dB for tones at or above noise in an SSB bandwidth; engaging NR alters the effective AGC threshold; nothing found on NR/NB with signals far below noise [measured] — repo [Fable-5.2/55 §C3](../../../highFidelity-triple_Robust_Modem/Fable-5.2/55-equipment-and-front-end-effects.md).
- Reciprocal mixing/phase noise: LO noise at 10 kHz from −155 dBc/Hz (best) to −99 dBc/Hz (legacy); nothing below 100 Hz offset found; ADC clip −8 to −10 dBm (IC-7300, preamp off) [measured] — repo [Fable-5.2/55 §C5–C6](../../../highFidelity-triple_Robust_Modem/Fable-5.2/55-equipment-and-front-end-effects.md) citing [Sherwood table](http://www.sherweng.com/table.html) [H].
- Network SDR latency: KiwiSDR 2024 ms ± 50 ms run to run (PPS-triggered burst test), versus 2–15 ms for local radios [measured] — repo [Fable-5.2/55 §B](../../../highFidelity-triple_Robust_Modem/Fable-5.2/55-equipment-and-front-end-effects.md) citing Gibbons (N8OBJ) 2022 [H].
- KiwiSDR audio: the official Python client implements an IMA ADPCM decoder, treats a "compressed" flag in each sound frame, defaults to compression on, and notes stereo (I/Q) mode is never compressed; the client README describes data as transferred uncompressed (inconsistent with the code) [software] — [jks-prv/kiwiclient source, client.py and README](https://github.com/jks-prv/kiwiclient) [SW]. KiwiSDR output rates are 12 kHz or 20.25 kHz (66.67 MHz ADC, CIC decimation; post-2024 CIC compensation leaves < 0.2 dB residual roll-off) [hobbyist analysis] — [hcab14 blog, 1 Jan 2024](https://hcab14.blogspot.com/2024/01/kiwisdr-gets-cic-compensating-filters.html) [H].
- CW Skimmer measures SNR with a 50 Hz signal filter, discards key-off samples and transitions, assumes Rayleigh fading for the signal estimate, estimates noise density across the whole 48/96/192 kHz receiver bandwidth and reports signal power over noise in 500 Hz, using about 45 s of data [software description] — [VE3NEA via N4ZR, RBN blog 2014](https://reversebeacon.blogspot.com/2014/03/understanding-signal-to-noise-ratio-snr.html) [H].

### Inferences
- The mark-length bias from a filter is proportional to its rise time × (1 − 2θ/g); it is therefore a function of B·Td (the 100 Hz/40 WPM and 50 Hz/20 WPM rows are identical). Decoders that estimate timing from the 50 %-of-*current*-amplitude crossings (adaptive threshold) remove most of this bias; fixed thresholds under QSB do not [theoretical inference].
- Fast AGC with ~10–25 ms release recovers within a space at ≤ 30 WPM, so the noise floor "pumps up" between marks — making spaces noisier than marks and biasing an energy detector's space statistics; slow AGC (0.8–1.2 s) holds gain through a word but a static crash can suppress the signal for ~0.1–1 s (one to several characters) [derived].
- IMA-ADPCM (4 bits/sample) adapts its step size after a large transient; after a static crash, weak CW may be quantised coarsely for several ms–tens of ms. For a decoder fed from KiwiSDR audio, the decoder sees a nonlinear, level-dependent quantisation noise floor in addition to radio noise; for I/Q (uncompressed) mode this does not apply [inference; not measured].
- A 2 s, ±50 ms network latency is irrelevant to receive-only decoding but matters to any timing reference (e.g., comparison against absolute-time beacons) and to remote keying, where jitter in the keying path directly distorts transmitted element lengths [inference].

### Gaps
- No measured data on WebSDR (PA3FWM) audio coding, nor on Opus/other codec settings used by remote-operation systems (RemoteRig, SmartLink, RCForb) and their effect on CW envelopes; search budget exhausted.
- No measured mark-length distortion from specific narrow CW filters (crystal or DSP) on real keyed signals was found; the theoretical Table 5 stands alone.
- BFO/pitch conventions (typical 400–1000 Hz sidetone/pitch settings, CW reverse) were not sourced; RIT/pitch offsets are equipment settings rather than channel physics.

## 6. VHF/UHF FM repeaters and embedded/automatic transmitters (MCW tone IDs, beacons, navaids, fox hunts)

### Takeaway
Automatic Morse identifiers on FM systems are tone-keyed (MCW) audio, typically 400–2000 Hz at
16–25 WPM, set well below voice deviation (amateur practice 0.5–1.5 kHz; US Part 90 rule 30–50 %
of maximum deviation), repeated every 10–30 min, and often overlapped by voice, CTCSS
(67–254.1 Hz, ~15 % deviation) and squelch tails/reverse bursts. Mobile Rayleigh fading at
VHF/UHF is fast (theoretical: 5–31 fades/s below −10 dB at 15–30 m/s) and, through FM threshold
effects, appears as noise bursts rather than tone-level changes. Aeronautical navaids send
1020 Hz MCW identifiers at about 7 WPM; ARDF foxes send MO-series codes at 8–15 WPM in fixed
time slots.

### Cited Findings
- US amateur station identification: at least every 10 minutes and at the end of a communication; by CW, an automatic identification device must not exceed 20 WPM [prescribed] — [47 CFR § 97.119 (Cornell LII copy)](https://www.law.cornell.edu/cfr/text/47/97.119) [S].
- US Part 90 (land mobile) automatic Morse identification: 20–25 WPM; keyed tone 1200 ± 800 Hz (400–2000 Hz); ID level 40 ± 10 % of maximum permissible modulation/deviation (adjusted with other modulation absent); with each transmission or every 15 min of continuous operation (30 min in the Public Safety Pool); oceanographic radars identify at the end of each acquisition cycle, ≤ 20 min apart, and spread-spectrum radiolocation stations ≤ 25 WPM [prescribed] — [47 CFR § 90.425 (Cornell LII copy)](https://www.law.cornell.edu/cfr/text/47/90.425) [S].
- Repeater-controller practice: CW deviation commonly set low, 0.5–1.5 kHz, to avoid disturbing voice [manufacturer manual] — [S-COM 7K manual p. 375 (ManualsLib)](https://www.manualslib.com/manual/1198620/S-Com-7k.html?page=375) [SW/manual]. Open-source SvxLink defaults: CW pitch 800 Hz, amplitude −6 dB, 20 WPM (100 characters/min), short identification about every 10 min suggested for repeaters [software] — [svxlink.conf(5) man page](https://manpages.ubuntu.com/manpages/noble/man5/svxlink.conf.5.html) [SW]. Other controller defaults seen only in search summaries (RC-1000 18 WPM/500 Hz; RI-300e example 16 WPM/400 Hz; Arcom RC-210 range 5–50 WPM, 0–3500 Hz) were not opened.
- CTCSS: 67–254.1 Hz tones, usually 15 % of system deviation (750 Hz on 5 kHz), engineered systems 10–20 %; tail elimination by a ~200 ms phase reversal (180°, or 120–135° found optimal for reed decoders); without it the squelch may stay open up to 1.5 s; standards EIA RS-220-A (1979) and TIA-603-E (2016) [encyclopedia, citing standards] — [Wikipedia, "Continuous Tone-Coded Squelch System"](https://en.wikipedia.org/wiki/Continuous_Tone-Coded_Squelch_System) [W].
- VOR (and ILS localizer, marker) identification: a modulated 1020 Hz tone sending a two- to four-letter Morse identifier at approximately 7 WPM; NASA built a prototype airborne decoder for it in 1969 [technical report] — [Meissner, "A Navigation-Aids Identification Decoder and Display", NASA TN D-5445 (1969)](https://ntrs.nasa.gov/api/citations/19690029467/downloads/19690029467.pdf) [T].
- ARDF (fox-hunt) transmitters, IARU Region 1 rules 2025: 3.5 MHz A1A, 1–5 W, 8–15 WPM, vertical antenna; 144 MHz A2A (tone-keyed or keyed-carrier-with-tone), 70–80 % modulation depth, 0.25–1 W ERP, 8–15 WPM, horizontal antenna 2–3 m high; 50 ppm stability; classic: codes MOE, MOI, MOS, MOH, MO5 each in its own minute of a 5-min cycle, finish beacon MO continuous, timing within 5 s; sprint: 12 s slots, slow set 10 WPM and fast set 15 WPM [prescribed] — [IARU R1 ARDF Rules Part B, 2025](https://www.iaru-r1.org/wp-content/uploads/2025/01/ARDF-Rules_B_2025.pdf) [S].
- THEORETICAL mobile fading (Clarke/Jakes isotropic scattering): 146 MHz at 15 m/s (f_m = 7.3 Hz) → 5.2 fades/s below −10 dB lasting 20 ms on average, 1.8/s below −20 dB lasting 5.6 ms; at 30 m/s 10.5/s (10 ms); 440 MHz at 30 m/s (f_m = 44 Hz) → 31.6/s of 3.3 ms; pedestrian 1.5 m/s at 146 MHz → 0.5/s of 200 ms [theoretical] — [30-ook-detection-limits-output.txt Table 6](../calculations/30-ook-detection-limits-output.txt), model from [Clarke (1968), Bell Syst. Tech. J. 47(6):957–1000, doi:10.1002/j.1538-7305.1968.tb00069.x](https://doi.org/10.1002/j.1538-7305.1968.tb00069.x) [P, DOI verified] and [Sklar (1997), IEEE Commun. Mag. 35(7):90–100, doi:10.1109/35.601747](https://doi.org/10.1109/35.601747) [P, DOI verified].

### Inferences
- An MCW ID on FM is an *audio* OOK signal: once the FM link is above threshold, the ID tone's amplitude is set by deviation, not RF level, so RF fading does not create QSB on the tone; instead, fades below FM threshold produce bursts of demodulated noise ("picket fencing") at the fade rate (Table 6 gives tens of fades/s at highway speeds) — these look like impulsive noise in the audio decoder [inference from FM theory; not measured here].
- Because ID deviation is 30–50 % (Part 90) or as low as 0.5–1.5 kHz (amateur practice) while voice peaks at ~5 kHz, the ID is typically 6–20 dB below voice peaks; when the ID is sent over voice, the decoder faces a strong speech interferer in the same audio band, separable only by the tone's narrow frequency and steady pitch [derived].
- De-emphasis in the receiver and pre-emphasis in the transmitter cancel nominally, but a controller injecting the ID after pre-emphasis (or a receiver without de-emphasis) changes the ID level by 6 dB per octave of tone frequency relative to the nominal reference [inference; standards not accessed].
- Squelch tails (up to ~1.5 s without reverse burst) and kerchunks produce loud broadband noise bursts right at the start/end of transmissions — exactly where an ID often sits [inference].
- ARDF signals have extreme dynamic range (runner approaches to within metres of a 1–5 W transmitter) and body-shadowing fades; MCW at 70–80 % depth means the carrier is present during spaces in tone-keyed mode (A2A "continuous carrier modulated by keyed AF tone"), so AM envelope detection must key on the tone, not the carrier [derived from rules].

### Gaps
- FM capture ratio values, FM threshold clicks for typical NBFM receivers, measured picket-fencing rates, and measured repeater ID levels relative to voice (on-air surveys) were not obtained (search budget exhausted; FAA AIM page refused automated access, ICAO Annex 10 not accessed). NDB identifier tone (400/1020 Hz) and speed are therefore not cited from a primary source here.
- No source on co-channel repeater ID collisions or on simultaneous voice-over-ID statistics.
- Fox-hunt practice outside IARU ARDF championship rules (e.g., informal 2 m hunts with FM MCW at varied speeds) was not documented.

## 7. Other paths: EME, meteor scatter, aircraft scatter, VHF aurora, satellite CW beacons

### Takeaway
EME CW is the extreme low-SNR case (the best human operators are credited with about −18 dB SNR
in 2500 Hz) with libration fading whose spread grows from ~0.4–4 Hz at 144 MHz to 25–160 Hz at
5.76 GHz; meteor scatter delivers mostly ≤ 0.1 s pings at 144 MHz (≈1 s at 50 MHz), which
historically drove HSCW to 400–2400 WPM read by machine/tape slowdown; VHF aurora turns a CW
note into a rough hiss through fast fading at rates up to several hundred Hz, while slow CW
survives; LEO satellite beacons drift by tens to hundreds of Hz per second near closest
approach (theoretical: 67 Hz/s at 145.9 MHz, 201 Hz/s at 435 MHz for a 400 km zenith pass).
Aircraft-scatter values found were only search snippets.

### Cited Findings
- EME: threshold S/N in 2500 Hz approximately −18 dB for "CW (best human operators)", versus −24 to −28 dB for JT65B decoders and −29 dB for WSPR, stated as approximate for AWGN, no QSB and Doppler spreading < 1 Hz; no derivation or listening-test data given [estimate by an expert author] — [Taylor (K1JT), "Quest for Optimum Coding and Modulation Schemes for EME", 13th Int. EME Conf., Florence 2008, Table 3](https://wsjt.sourceforge.io/EME_Florence_2008.pdf) [conference paper, non-peer-reviewed]; also tabulated in repo [Fable-5.2/41 §3](../../../highFidelity-triple_Robust_Modem/Fable-5.2/41-eme-systems-practice-and-environment.md).
- The same paper states WSPR (≈6 Hz wide) is about one-quarter the bandwidth of 20 WPM CW, i.e. it treats 20 WPM CW as ≈24 Hz wide [derived from the source's statement].
- EME libration spreading (self-echo, ±40° latitude; K1JT model fitted to measurements): limb-to-limb maximum/median 4/2.2 Hz at 144 MHz, 12/7 Hz at 432 MHz, 37/19 Hz at 1296 MHz, 164/86 Hz at 5760 MHz (model value), 295/156 Hz at 10.4 GHz; w50 medians 0.4, 1.2, 4, 25, 58 Hz; measured w50/w10 2.3/6.9 Hz at 432 MHz and 6.2/18.9 Hz at 1296 MHz; maximum self-echo Doppler ±440 Hz at 144 MHz, ±4 kHz at 1296 MHz, ±30 kHz at 10 GHz; coherence times several seconds at 144 MHz, a few tenths of a second at 1296 MHz, ~20 ms at 10 GHz [measured/modelled] — repo [Fable-5.2/40 Doppler spread](../../../highFidelity-triple_Robust_Modem/Fable-5.2/40-eme-lunar-scattering-and-geometry.md) and [Fable-5.2/41 band table, §4](../../../highFidelity-triple_Robust_Modem/Fable-5.2/41-eme-systems-practice-and-environment.md) citing [Taylor (2010), "Frequency-dependent characteristics of the EME path"](https://wsjt.sourceforge.io/EME2010_K1JT.pdf) [conference paper] and [Taylor, ARRL Handbook 2010 ch. 30](https://wsjt.sourceforge.io/Hbk_2010_Ch30_EME.pdf) [B].
- EME practice: a 2025 5.76 GHz expedition made 3 of 31 contacts in CW; CW on 5760 MHz was "unreadably destroyed" by a co-channel 20 MHz Wi-Fi signal whose gaps a digital mode exploited [anecdotal] — repo [Fable-5.2/41 table](../../../highFidelity-triple_Robust_Modem/Fable-5.2/41-eme-systems-practice-and-environment.md) citing EME newsletters [H].
- Meteor scatter HSCW: early 1950s MS CW at 25–35 WPM (some 50); tape-slowed CW to 100 WPM; European HSCW 2000 lpm (400 WPM) or more; North American practice typically 4000–10,000 lpm (800–2000 WPM), usual limit ~12,000 lpm, maximum reported 18,600 lpm; at 144 MHz most pings are < 1 s and many ≤ 0.1 s, so at 10,000 lpm only ~1/5–1/2 of pings carry usable information; 50 MHz pings average ~1 s with occasional ≥ 5 s; 432 MHz pings few, short and weak; overdense bursts rare outside major showers; Doppler rarely observed on underdense pings; ping rate from a few per 30 min up to 4–5 per minute; sporadic rates peak ~06 local time, minimum ~18 local [measured/anecdotal practitioner data] — [Ennis (W8WN), "Utilizing the Constant Bombardment of Cosmic Debris for Routine Communication", QST Nov 2000 pp. 28–32 (preprint)](https://www.qsl.net/w8wn/hscw/papers/hscw_art.html) [M].
- VHF aurora (145 MHz, Middle Europe, 1957–1963 amateur network, ~100 W CW, 4–10 element Yagis): aurorally propagated VHF signals carry a characteristic growl or hiss from fast fading at audio rates up to several hundred Hz, rising in pitch with carrier frequency; AM phone is badly garbled while relatively slow CW gets through; a BFO note is usually not clean; strongest signals with antennas pointed north regardless of great-circle bearing [measured/observational] — [Lange-Hesse (1964), in *Arctic Communications* (AGARDograph 78), pp. 253–262, doi:10.1016/B978-0-08-010828-5.50026-6](https://ntrs.nasa.gov/api/citations/19650029499/downloads/19650029499.pdf) [P/conference proceedings, DOI verified].
- HF auroral "flutter" values (5–73 Hz) are under question 1.
- THEORETICAL LEO Doppler (circular orbit, non-rotating Earth, zenith pass): 400 km — 145.9 MHz max shift ±3.5 kHz at 0° elevation and max rate 67 Hz/s at closest approach (40 Hz across a 0.6 s character, ~200 Hz across a 3 s word at 20 WPM); 435 MHz ±10.5 kHz, 201 Hz/s; 29.45 MHz ±0.7 kHz, 13.6 Hz/s; 2.4 GHz ±58 kHz, 1.1 kHz/s; 800 km — 145.9 MHz ±3.2 kHz, 30 Hz/s [theoretical] — [30-ook-detection-limits-output.txt Table 7](../calculations/30-ook-detection-limits-output.txt).

### Inferences
- At 144 MHz EME (spread ≈ 0.4–4 Hz, coherence several seconds) CW behaves like slow QSB plus a slightly broadened tone; at ≥ 1296 MHz the spread (≈ 4–37 Hz) approaches or exceeds 1/Td at normal speeds, so the echo is a rough, noise-like tone and narrow (< spread) filters lose energy; at 5.76–10 GHz (25–160 Hz) coherent narrowband CW detection is impossible and only energy detection over the spread bandwidth remains [derived].
- Meteor pings of ≤ 0.1 s at 144 MHz hold less than one 20 WPM character; for conventional speeds MS CW is a stream of fragments, which is why HSCW (hundreds to thousands of WPM, Td ≈ 0.5–3 ms) was used; such signals need tens of kHz of audio-equivalent keying bandwidth only in the sense of 1/Td ≈ 0.3–2 kHz, still inside an SSB filter up to ~10,000 lpm as the source notes [derived].
- LEO beacon drift (30–200 Hz/s) exceeds a 50–100 Hz CW filter within ~0.5–3 s, so a decoder must track pitch continuously; outside the closest-approach minute the rate is much lower [derived].

### Gaps
- Aircraft scatter: only search-result summaries were seen (±200 Hz Doppler at 2 m from one listener's page; openings 30 s to a few minutes; 10/24 GHz needing multiple passes) — pages not opened, so not used as findings.
- Quantitative VHF auroral Doppler spread/shift (Hz) at 50/144 MHz: the only number seen (≈300 Hz shift at 144 MHz, amateur web page, 2012) could not be opened (404) and is not used; radar literature on VHF auroral echo spectra was not reached before the search budget ran out.
- Satellite CW beacon practice (speeds, powers) and equatorial VHF/UHF scintillation (ITU-R P.531) were not accessed.
- The frequency dependence of meteor trail duration (e.g., a statement that a 30 s trail at 50 MHz lasts 3 s at 144 MHz) was seen only in a search snippet.

## 8. Theoretical detection limits for Morse on-off keying (labelled THEORETICAL)

### Takeaway
THEORETICAL (stdlib program, assumptions listed): a dot at 20 WPM carries Ed/N0 = SNR2500 + 21.8
dB (key-down power; 27.8 dB at 5 WPM, 18.8 dB at 40 WPM). For a 1 % element error rate with
perfect timing in white Gaussian noise, the noncoherent matched filter needs Ed/N0 ≈ 11.4 dB
(coherent 10.3 dB), i.e. SNR2500 ≈ −10.4 dB at 20 WPM (−16.4 dB at 5 WPM, −7.4 dB at 40 WPM);
a 500 Hz pre-detection filter with energy integration costs a further ~4 dB at 20 WPM;
slow Rayleigh fading without diversity raises the 1 % requirement to Ed/N0 ≈ 25.3 dB
(SNR2500 ≈ +3.5 dB at 20 WPM) — 14 dB worse. The quoted "−18 dB best human" EME figure
corresponds to only 3.8 dB per dot at 20 WPM, below what even an ideal coherent element detector
needs for 10 % element errors (5.2 dB), so it is credible only at slow speeds and/or with
character-level redundancy. The RBN's per-skimmer reporting floor (~4 dB in 500 Hz) is ≈ −3 dB in
2500 Hz, far above the element-detection limit, reflecting spot validation rather than detection.

### Cited Findings
- Timing convention: dash = 3 dots; intra-character space 1 dot; inter-letter 3 dots; inter-word 7 dots [prescribed] — [Rec. ITU-R M.1677-1 (10/2009) §2](https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1677-1-200910-I!!PDF-E.pdf) [S]. With the PARIS 50-unit word, Td = 1.2/WPM s: 240 ms at 5 WPM, 60 ms at 20 WPM, 30 ms at 40 WPM; PARIS key-down duty 22/50 = −3.57 dB average-to-key-down power [derived] — [30-ook-detection-limits-output.txt Table 1](../calculations/30-ook-detection-limits-output.txt).
- Energy scaling: Ed/N0 [dB] = SNR2500 + 10·log10(2500·Td) = SNR2500 + 27.78 (5 WPM), 24.77 (10), 21.76 (20), 20.00 (30), 18.75 (40) [theoretical] — [Table 1](../calculations/30-ook-detection-limits-output.txt).
- Required per-dot Ed/N0 (dB) for element error rate Pe (equal priors, optimum threshold, perfect timing/frequency) [theoretical] — [Table 2](../calculations/30-ook-detection-limits-output.txt):

  | Pe | coherent | noncoherent MF (M=1) | M=10 | M=30 | M=150 | Rayleigh, MF | Rayleigh, M=30 |
  |---|---|---|---|---|---|---|---|
  | 10⁻¹ | 5.17 | 7.17 | 10.47 | 12.35 | 15.39 | 12.41 | 17.97 |
  | 10⁻² | 10.34 | 11.37 | 13.89 | 15.51 | 18.28 | 25.29 | 30.23 |
  | 10⁻³ | 12.81 | 13.52 | 15.65 | 17.11 | 19.72 | 36.74 | 41.29 |

  (M = B·Td independent samples integrated after a pre-detection filter of noise bandwidth B; at 20 WPM, B = 100/250/500/2500 Hz gives M = 6/15/30/150.)
- Required key-down SNR in 2500 Hz (dB) at Pe = 10⁻² [theoretical] — [Table 3](../calculations/30-ook-detection-limits-output.txt): 5 WPM: coherent −17.4, noncoherent MF −16.4, 100 Hz −12.6, 500 Hz −9.9, Rayleigh MF −2.5; 20 WPM: −11.4, −10.4, −8.5, −6.3, +3.5; 40 WPM: −8.4, −7.4, −6.3, −4.3, +6.5. At Pe = 10⁻¹: noncoherent MF −20.6 (5 WPM), −17.6 (10), −14.6 (20), −11.6 (40). Average-power SNR is 3.57 dB lower than the key-down figures for PARIS text.
- Underlying theory: noncoherent detection/integration statistics of Marcum and fluctuating-target (Swerling) models — [Marcum (1960), IRE Trans. Inf. Theory 6(2):59–267, doi:10.1109/TIT.1960.1057560](https://doi.org/10.1109/TIT.1960.1057560) [P, DOI verified]; [Swerling (1960), IRE Trans. Inf. Theory 6(2):269–308, doi:10.1109/TIT.1960.1057561](https://doi.org/10.1109/TIT.1960.1057561) [P, DOI verified].
- Commonly quoted thresholds traced: (i) human: −18 dB in 2500 Hz for "best human operators" (K1JT 2008, an approximate figure without stated speed, listening test or derivation; see question 7); (ii) machine: RBN/CW Skimmer reports key-down signal over noise in 500 Hz (subtract 7.0 dB for 2500 Hz); on the 2023 CQ WW CW Saturday the lowest reported value was −2 dB (−9 dB in 2500 Hz), the 1st percentile 4 dB, and the median over 195 busy skimmers of each skimmer's 1st-percentile SNR was 4.0 dB (range 0–12 dB), i.e. ≈ −3 dB in 2500 Hz; the non-contest day gave the same 4.0 dB median floor [measured] — [30-rbn-occupancy-output.txt](../calculations/30-rbn-occupancy-output.txt); SNR definition from [RBN blog 2014](https://reversebeacon.blogspot.com/2014/03/understanding-signal-to-noise-ratio-snr.html) [H].
- Per-dot Ed/N0 implied by those thresholds [theoretical conversion] — [Table 4](../calculations/30-ook-detection-limits-output.txt): −18 dB SNR2500 ⇒ 9.8 dB (5 WPM), 6.8 (10), 3.8 (20), 0.8 (40); RBN floor 4 dB/500 Hz ⇒ 24.8 dB (5 WPM), 18.8 (20), 15.8 (40).
- Necessary-bandwidth rule (non-theoretical but related): 3B–5B = 50–83 Hz at 20 WPM, 100–167 Hz at 40 WPM [prescribed/derived] — [47 CFR § 2.202](https://www.law.cornell.edu/cfr/text/47/2.202); [Table 1](../calculations/30-ook-detection-limits-output.txt).

### Inferences
- The gap between the ideal noncoherent element detector and a practical 500 Hz-filter energy detector (≈3–6.5 dB at Pe = 10⁻², larger at slow speeds where B·Td is large) is the theoretical payoff of matching the detection bandwidth to the element rate; the remaining ≈1 dB between noncoherent and coherent detection is small, so phase tracking is not worth much for OOK at these error rates [theoretical inference].
- Slow Rayleigh fading dominates everything else: without diversity (repetition, longer integration across independent fades, or character/word-level coding) the 10⁻² element error point moves by ~14 dB. Because a dash spans three dot-times and words span seconds, Morse decisions made over longer windows (with context) can recover some of this as time diversity when the fading is faster than a character; with slow QSB (S ≤ 0.5 Hz) no such diversity exists within a word [inference].
- The −18 dB human figure implies per-dot Ed/N0 ≤ 6.8 dB at ≥ 10 WPM, where even ideal per-element decisions err ≥ 5–10 % of the time; human copy at that level must rely on slow speed, dash energy (+4.8 dB), repetition and language/callsign context. This supports treating "−18 dB" as a best-case operator estimate for slow, expected messages, not a general per-element limit [inference].
- Better methods exist than the element-by-element model here: joint sequence (Viterbi/HMM) decoding over the Morse grammar, soft decisions and language priors can approach lower SNR per correct character than independent element thresholds; the tables bound element decisions only [inference; decoder literature is outside this note's scope].

### Gaps
- No peer-reviewed listening study that measures human Morse copy threshold versus SNR and speed was accessed here (belongs to scope 20; the commonly repeated "ear acts like a ~50 Hz filter" claim could not be traced before the search budget ran out).
- No published per-element or per-character error-rate measurements for machine CW decoders versus SNR were accessed (scope 40).
- The theory assumes perfect timing and frequency; acquisition losses for unknown speed, pitch and drift are not quantified here.

## 9. Scenario taxonomy for reproducible decoder testing (moderate / hard / worst case)

### Takeaway
The classes below combine separately sourced parameter ranges; no source observes all "worst"
values together, so the worst-case rows are deliberate stress combinations. Each class should be
run as independent factors (fading, noise, interference, equipment) as well as combined, and all
SNRs should state the bandwidth and whether power is key-down or average.

### Cited Findings
**HF skywave (sources: questions 1–5)**

| Factor | HF-moderate | HF-hard | HF-worst (stress) |
|---|---|---|---|
| Speed | 14–38 WPM (non-contest RBN p5–p95) | 25–41 WPM (contest p5–p99) | 5–60 WPM; hand-sent irregularity (scope 10–11) |
| SNR2500, key-down | +10 to −5 dB | −5 to −15 dB | −15 to −20 dB (beyond −18 dB "best human") |
| Fading | Rician/Rayleigh, 2σ 0.05–0.5 Hz (F.1487 mid-lat quiet/moderate; Watterson) | Rayleigh 1–2 Hz (F.1487 disturbed, UK 95th pct) and/or 10 Hz flutter (F.520, F.1487 high-lat moderate) | 30 Hz (F.1487 high-lat disturbed) to 50–70 Hz (auroral, instrument-limited) |
| Doppler shift / rate | ±0.1–0.3 Hz | ±1–5 Hz; 0.1–0.25 Hz/s (flare) | 13–25 Hz (single high-lat event); ±60 Hz plume spreads |
| Multipath | 0.5–1 ms two paths (flat) | 2–7 ms (NVIS disturbed) | 7–12 ms (selective across 100 Hz) |
| Discrete echoes | none | LP/SP echo 35–125 ms at −3 to −10 dB | RTW 130–140 ms + LP+1 270 ms; LDE ~220 ms near S9 |
| Noise | Gaussian, Fa 34–41 dB at 10 MHz; Vd(250 Hz) 1.5–4 dB | Vd 4–7 dB; man-made mains-periodic bursts (20 ms) 0.6–10 % burst time | Vd 8–11 dB; local storm crash bursts ~0.1–3 s; PV/SMPS +30 dB |
| QRM | 0.9–1.7 spotted CW signals/kHz, spacing median 500 Hz | 2.4–4 /kHz, median 300–400 Hz, 12–22 % ≤ 200 Hz; FT8/FT4 bursts | zero-beat pileup callers σ 150 Hz (trainer model), clicks from 0.8 ms-rise neighbours, OTH radar 10–81 sweeps/s 12–360 kHz |
| Transmitter | 5 ms raised-cosine/Blackman edges; drift < 1 Hz/min | 1–2 ms edges; on/off delay asymmetry 1.5/3.6 ms; drift few Hz | chirp/hum/backwave (unquantified in sources: parameterise), 20–100 ppm offsets |
| Receiver | 250–500 Hz filter, slow AGC (0.8–1.2 s) or fixed gain | 50–100 Hz filter (rise 7–14 ms), fast AGC (≤ 10/25 ms), NB on | AGC captured by impulses (~100 ms recovery), ADC clip, KiwiSDR ADPCM audio + 2 s latency |

**VHF/UHF FM repeater and embedded IDs (question 6)**

| Factor | FM-moderate | FM-hard | FM-worst (stress) |
|---|---|---|---|
| ID format | 800 Hz (400–2000 Hz), 20 WPM (Part 97 ≤ 20; Part 90 20–25) | 16–25 WPM, tone near voice formants | 5–50 WPM programmable range; unusual tones 400 or 2000 Hz |
| ID level | 1–2.5 kHz dev (30–50 % of 5 kHz), clean full-quieting link | 0.5 kHz dev (amateur low setting); voice over ID | ID ≥ 20 dB below voice peaks; co-channel repeater IDs overlapping |
| Ancillary | CTCSS 67–254 Hz at 750 Hz dev | squelch tail / reverse burst 150–200 ms at ID start/end | squelch tail up to 1.5 s, kerchunks |
| Mobile fading (theoretical) | pedestrian 146 MHz (0.5 fades/s at −10 dB) | 146 MHz, 15–30 m/s (5–10 fades/s, 10–20 ms) near FM threshold | 440 MHz, 30 m/s (31 fades/s, 3 ms) below threshold → noise bursts; capture by stronger co-channel |

**Other paths (question 7)**

| Path | Moderate | Hard | Worst (stress) |
|---|---|---|---|
| EME CW | 144 MHz, spread 0.4–4 Hz, SNR2500 −10 to −15 dB | 432–1296 MHz, spread 1–37 Hz, Doppler ±1.3–4 kHz, SNR −15 to −18 dB | 5.76–10 GHz, spread 25–300 Hz, Wi-Fi co-channel, SNR ≤ −18 dB |
| Meteor scatter | 50 MHz pings ~1 s, conventional CW 25–35 WPM | 144 MHz pings ≤ 0.1 s; HSCW 2000–6000 lpm | 432 MHz few short pings; 10,000–18,600 lpm |
| VHF aurora | 50 MHz slow CW, rough tone | 144 MHz growl up to several hundred Hz fading rate | strong aurora, multiple arrival directions |
| LEO satellite beacon | 29 MHz, ≤ 14 Hz/s | 146 MHz, ±3.5 kHz, ≤ 67 Hz/s | 435 MHz–2.4 GHz, 200–1100 Hz/s |
| Navaid/ARDF beacons | VOR 1020 Hz MCW ~7 WPM; ARDF 8–15 WPM | ARDF 144 MHz A2A 70–80 % depth, ±7.2 kHz (50 ppm) offset | near-field overload/body shadowing, 12 s sprint slots |

### Inferences
- For reproducibility, the decoder test harness should treat each row as a parameter range with an explicitly seeded random process (Rayleigh/Rician fading with Gaussian Doppler spectrum of given 2σ; Middleton-like or APD-matched impulsive noise of given Vd; QRM drawn from the measured RBN spacing distribution), and report results per factor before combinations; F.1487/F.520 channels provide standard anchors [inference].
- "Worst case" combinations (30 Hz spread with 7 ms delay and −18 dB SNR) are standard test points, not observed joint events (repo [Fable-5.2/33](../../../highFidelity-triple_Robust_Modem/Fable-5.2/33-hf-channel-models-and-simulators.md) makes the same point for F.1487); failure there is informative, not disqualifying [inference].

### Gaps
- Parameters for chirp, hum, backwave, remote-codec artefacts, FM capture and aircraft scatter are placeholders without sourced magnitudes.
- No dataset of real received CW with labelled channel conditions was identified here (datasets are scope 60).

## 10. Sources: bibliography, classification, DOI verification and search ledger

### Takeaway
Primary standards (ITU-R, CFR, IARU rules) and peer-reviewed propagation/statistics papers anchor
the channel values; equipment and Morse-specific practice rests mostly on trade-magazine,
hobbyist and software sources. All DOIs recorded below were verified against Crossref (or the
doi.org handle API) on 2026-12-17 unless marked otherwise.

### Cited Findings
**Standards and regulations [S]**
- ITU-R M.1677-1 (10/2009), *International Morse code*. https://www.itu.int/dms_pubrec/itu-r/rec/m/R-REC-M.1677-1-200910-I!!PDF-E.pdf — read (§2 element ratios).
- 47 CFR § 97.119, Station identification. https://www.law.cornell.edu/cfr/text/47/97.119 — read (eCFR blocked automated access; LII copy used).
- 47 CFR § 90.425, Station identification (Part 90). https://www.law.cornell.edu/cfr/text/47/90.425 — read.
- 47 CFR § 2.202, Bandwidths (necessary-bandwidth formulae, equivalent to ITU-R SM.1138). https://www.law.cornell.edu/cfr/text/47/2.202 — read.
- IARU Region 1 ARDF Working Group, *Rules for Championships in Amateur Radio Direction Finding, Part B — Competition*, version 2025 (valid 1 Jan 2025). https://www.iaru-r1.org/wp-content/uploads/2025/01/ARDF-Rules_B_2025.pdf — read (T2.6–T2.8, S6).
- ITU-R F.1487-0 (05/2000), F.520-2 (1992, withdrawn), P.372-18 (09/2026), P.842-5, P.1321, M.1874-1, Rep. SM.2155, MIL-STD-188-141B — cited through repo chapters 31, 33, 50, 55 (URLs given inline above); not re-read here.
- EIA RS-220-A and TIA-603-E — cited only via Wikipedia; not accessed.

**Peer-reviewed journals/conference proceedings [P] (DOIs verified via Crossref unless noted)**
- Watterson, C. C., Juroshek, J. R., & Bensema, W. D. (1970). Experimental confirmation of an HF channel model. *IEEE Trans. Commun. Technol.* 18(6), 792–803. doi:10.1109/TCOM.1970.1090438 — verified; values via repo.
- Stocker, A. J., & Warrington, E. M. (2011). The effect of solar activity on the Doppler and multipath spread of HF signals received over paths oriented along the midlatitude trough. *Radio Science* 46(1), RS1014. doi:10.1029/2010RS004482 — verified (abstract read).
- Warrington, E. M., & Stocker, A. J. (2003). Measurements of the Doppler and multipath spread of HF signals received over a path oriented along the midlatitude trough. *Radio Science* 38(5). doi:10.1029/2002RS002815 — verified.
- Chum, J., Urbář, J., Laštovička, J., Cabrera, M. A., Liu, J.-Y., Bonomi, F. A. M., et al. (2018). Continuous Doppler sounding of the ionosphere during solar flares. *Earth, Planets and Space* 70, 198. doi:10.1186/s40623-018-0976-4 — verified; values via repo.
- Luo, Y., Chernogor, L., Garmash, K., Guo, Q., Rozumenko, V., & Zheng, Y. (2021). Dynamic processes in the magnetic field and in the ionosphere during the 30 August–2 September 2019 geospace storm: influence on high frequency radio wave characteristics. *Ann. Geophys.* 39(4), 657–685. doi:10.5194/angeo-39-657-2021 — verified; values via repo.
- Balser, M., & Smith, W. B. (1962). Some statistical properties of pulsed oblique HF ionospheric transmissions. *J. Res. NBS* 66D(6), 721–730. https://nvlpubs.nist.gov/nistpubs/jres/66D/jresv66Dn6p721_A1b.pdf — via repo; no DOI recorded.
- Spaulding, A. D., Roubique, C. J., & Crichlow, W. Q. (1962). *J. Res. NBS* 66D(6), 713– (atmospheric-noise APDs at 0.64 Hz–10 kHz bandwidths). https://nvlpubs.nist.gov/nistpubs/jres/66D/jresv66Dn6p713_A1b.pdf — via repo.
- Christian, H. J., Blakeslee, R. J., Boccippio, D. J., Boeck, W. L., Buechler, D. E., Driscoll, K. T., et al. (2003). Global frequency and distribution of lightning as observed from space by the Optical Transient Detector. *J. Geophys. Res. Atmos.* 108(D1). doi:10.1029/2002JD002347 — verified; abstract read.
- Spaulding, A. D., & Middleton, D. (1977). Optimum reception in an impulsive interference environment—Part I: Coherent detection. *IEEE Trans. Commun.* 25(9), 910–923. doi:10.1109/TCOM.1977.1093943 — verified (bibliographic only).
- Rice, S. O. (1945). Mathematical analysis of random noise. *Bell Syst. Tech. J.* 24(1), 46–156. doi:10.1002/j.1538-7305.1945.tb00453.x — verified.
- Clarke, R. H. (1968). A statistical theory of mobile-radio reception. *Bell Syst. Tech. J.* 47(6), 957–1000. doi:10.1002/j.1538-7305.1968.tb00069.x — verified.
- Sklar, B. (1997). Rayleigh fading channels in mobile digital communication systems, Part I: Characterization. *IEEE Commun. Mag.* 35(7), 90–100. doi:10.1109/35.601747 — verified.
- Marcum, J. (1960). A statistical theory of target detection by pulsed radar. *IRE Trans. Inf. Theory* 6(2), 59–267. doi:10.1109/TIT.1960.1057560 — verified (Crossref on second attempt; doi.org handle also resolves).
- Swerling, P. (1960). Probability of detection for fluctuating targets. *IRE Trans. Inf. Theory* 6(2), 269–308. doi:10.1109/TIT.1960.1057561 — verified.
- Lange-Hesse, G. (1964). V.H.F.-bistatic-aurora communications as a function of geomagnetic activity and magnetic latitude. In *Arctic Communications* (Proc. 8th AGARD Ionospheric Research Committee meeting, Athens, July 1963; AGARDograph 78), Pergamon/NATO, pp. 253–262. doi:10.1016/B978-0-08-010828-5.50026-6 — verified; full chapter read via NASA NTRS 19650029499.
- Fitzgerald (1999) doi:10.1029/1998RS900013 and other high-latitude/equatorial papers are cited only via repo chapter 32 and were not re-verified here. Stocker, A. J., Warrington, E. M., & Siddle, D. R. (2013). Observations of Doppler and delay spreads on HF signals received over polar cap and trough paths at various stages of the solar cycle. *Radio Science* 48, 638–645. doi:10.1002/2013RS005264, cited via repo chapter 32; DOI verified at Crossref on 2026-12-17. (The earlier "not resolved" entry here used a mistyped 10.1029 prefix; corrected.)

**Technical reports [T]**
- Meissner, C. W., Jr. (1969). *A Navigation-Aids Identification Decoder and Display*. NASA TN D-5445, Langley Research Center. https://ntrs.nasa.gov/api/citations/19690029467/downloads/19690029467.pdf — read (VOR ID 1020 Hz, ~7 WPM).
- Spaulding & Washburn, NTIA Report 85-173 (1985); Spaulding & Disney, OT Report 74-38 (1974); Le Vine, NASA TM-87788 (1986); Lemmon & Behm NTIA 91-277/93-293; NRL 1993 (ADA273363); MITRE 1994 — via repo chapters 32, 33, 50 (URLs inline above).
- Angling (2001), University of Leicester PhD thesis [Th] — via repo chapter 32.

**Trade magazines [M]**
- Grammer, G. (W1DF) (1966). Why key clicks? *QST*, October 1966 (RF Cafe reprint). https://rfcafe.com/references/qst/why-key-clicks-october-1966-qst.htm — read.
- Ennis, S. (W8WN) (2000). Utilizing the constant bombardment of cosmic debris for routine communication. *QST*, November 2000, pp. 28–32 (author preprint). https://www.qsl.net/w8wn/hscw/papers/hscw_art.html — read.
- Hansen, M. (VE7CA) (2006). Perfecting a QSK system. *QEX*, March/April 2006, pp. 1–4 of reprint. https://www.qsl.net/ve7ca/HBR/HBR200/Perf_QSK_QEX_Mar06.pdf — read.
- Egano, F. (IK3XTV) (2016). A study of long path echoes. *QEX*, November/December 2016 (page footer; file name says Jan/Feb 2017). https://www.qsl.net/ik3xtv/ARCHIVIO/QEX%20JanFeb%202017%20Article%20%20a%20study%20of%20long%20path%20echoes.pdf — read.
- Danzer, P. (N1II) (2024). Product Review: PreppComm MMX. *QST*, March 2024, pp. 42–46. https://www.arrl.org/files/file/ProductReviewsForDeb/2024/pr032024.pdf — read (keying waveform figure).
- Spatta, G. (W1GKS) (2026). The launch of the Clean Signal Initiative. *QST*, April 2026. https://www.arrl.org/files/file/QST%20Binaries/April%202026/Spatta%20Clean%20Signal%20Initiative.pdf — read (text extracted).
- ARRL News items of 12 Nov 2019 and 15 Dec 2021 summarising IARUMS newsletters (URLs inline) — read [M/H; secondary to IARUMS newsletters, which were not opened].

**Conference papers / handbooks (non-peer-reviewed) [B]**
- Taylor, J. (K1JT) (2008). Quest for optimum coding and modulation schemes for EME. 13th Int. EME Conference, Florence. https://wsjt.sourceforge.io/EME_Florence_2008.pdf — read.
- Taylor (2010) EME path characteristics; Taylor, ARRL Handbook 2010 ch. 30 — via repo chapters 40–41.

**Software documentation/source [SW]**
- VE3NEA, *Morse Runner* source (Delphi; MPL 2.0), files Contest.pas, Qsb.pas, QrnStn.pas, QrmStn.pas, DxStn.pas, DxOper.pas, RndFunc.pas, VCL/MorseKey.pas, master branch accessed 2026-12-17. https://github.com/VE3NEA/MorseRunner — read.
- jks-prv, *kiwiclient* (KiwiSDR Python client), README and kiwi/client.py, master accessed 2026-12-17. https://github.com/jks-prv/kiwiclient — read.
- SvxLink, svxlink.conf(5) manual page (Ubuntu noble). https://manpages.ubuntu.com/manpages/noble/man5/svxlink.conf.5.html — read.
- S-COM 7K repeater controller manual, p. 375 (ManualsLib). https://www.manualslib.com/manual/1198620/S-Com-7k.html?page=375 — read.

**Hobbyist web/blog/forum [H], encyclopedia [W], data**
- Smith, D. T. (KF6DX) (2003). CW bandwidth. https://www.qsl.net/n5na/pages/cwbandwidth1/cwbandwidth1.html — read (qualitative).
- Lorona, A. (W6LX) (2020). Elecraft mailing list post, 9 June 2020. https://mail-archive.com/elecraft@mailman.qth.net/msg241047.html — read.
- Codella, C. (W2PA) (2009). 80m echo observations. https://sites.google.com/site/radiow2pa/Home/articles/80m-echo-observations — read.
- Smith, P. (N4ZR) quoting A. Shovkoplyas (VE3NEA) (2014). Understanding signal-to-noise ratio (SNR). Reverse Beacon Network blog, 5 March 2014. https://reversebeacon.blogspot.com/2014/03/understanding-signal-to-noise-ratio-snr.html — read.
- N6TV (presenter callsign; personal name not stated on the slides) (2015). CW and RTTY Skimmer and the Reverse Beacon Network, Dayton Hamvention 2015 slides. https://www.kkn.net/~n6tv/N6TV_Dayton_2015_CW_Skimmer.pdf — read (text extracted).
- hcab14 (2024). KiwiSDR gets CIC compensating filters. https://hcab14.blogspot.com/2024/01/kiwisdr-gets-cic-compensating-filters.html — read.
- Wikipedia, Continuous Tone-Coded Squelch System (accessed 2026-12-17). https://en.wikipedia.org/wiki/Continuous_Tone-Coded_Squelch_System — read [W].
- Reverse Beacon Network daily spot archives 20231125.zip and 20231122.zip. https://data.reversebeacon.net/rbn_history/ — downloaded temporarily and analysed (measured data; not stored).

**Repository research reused (cite with the primary sources given above)**
- [Fable-5.2/31](../../../highFidelity-triple_Robust_Modem/Fable-5.2/31-skywave-dispersion-midlatitude-nvis-longhaul.md), [Fable-5.2/32](../../../highFidelity-triple_Robust_Modem/Fable-5.2/32-skywave-dispersion-highlatitude-equatorial.md), [Fable-5.2/33](../../../highFidelity-triple_Robust_Modem/Fable-5.2/33-hf-channel-models-and-simulators.md), [Fable-5.2/40](../../../highFidelity-triple_Robust_Modem/Fable-5.2/40-eme-lunar-scattering-and-geometry.md), [Fable-5.2/41](../../../highFidelity-triple_Robust_Modem/Fable-5.2/41-eme-systems-practice-and-environment.md), [Fable-5.2/50](../../../highFidelity-triple_Robust_Modem/Fable-5.2/50-noise-and-interference-mf-hf.md), [Fable-5.2/55](../../../highFidelity-triple_Robust_Modem/Fable-5.2/55-equipment-and-front-end-effects.md); chapter [30](../../../highFidelity-triple_Robust_Modem/Fable-5.2/30-skywave-signal-level-and-outages.md) (path loss/outages) was consulted but its loss-budget values are not Morse-specific and are not repeated.

### Inferences
- Morse-specific channel literature is thin: the quantitative physics comes from HF data-modem and radar research, while Morse-specific effects (keying envelopes, CW filters, IDs, HSCW, skimmer statistics) are documented mainly in QST/QEX, standards for identification, and software. Conclusions that depend on the latter should be treated as practice-grade evidence [inference].
- The RBN archives are the most useful public, quantitative Morse-specific dataset found for interference density and machine-reporting floors; their selection effects (CQ-only, skimmer validation, de-duplication) must accompany any use [inference].

### Gaps
- **Searched and not found** (before the shared web-search budget was exhausted): quantitative chirp measurements; human ear "50 Hz filter" claim origin; VHF auroral Doppler spread in Hz from a primary source; measured pileup caller distributions; FM capture-ratio and picket-fencing measurements; LED/SMPS quantitative HF noise from a regulator; OOK error rates in measured atmospheric noise; WebSDR and remote-operation codec behaviour.
- **Identified but not accessed:** ICAO Annex 10 Vol. I (navaid identification specifications); FAA AIM chapter 1 (HTTP 403); ARRL "R-S-T system" page (404); Ofcom/RSGB VDSL report (URL served HTML); ITU-R SM.1138 and SM.328 themselves; IARUMS newsletters (only ARRL summaries read); Nature (1928) round-the-world echo note; an amateur 144 MHz aurora Doppler page (404); aircraft-scatter pages (zs6bte, Wikipedia "Airplane scatter"); the N1EU/W8JI FT-1000D key-click modification page; Akima/Spaulding atmospheric-noise digital-performance reports; Rice (1963) FM-click theory; Jakes (1974) *Microwave Mobile Communications*.
- **Contradictions noted:** kiwiclient README says audio is transferred uncompressed while its code defaults to IMA-ADPCM compression; the IK3XTV QEX article's file name (Jan/Feb 2017) differs from its page footer (Nov/Dec 2016); repo chapter 50's "250 Hz filter impulse response about 0.25 s" appears inconsistent with 1/B ≈ 4 ms.
