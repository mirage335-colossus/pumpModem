# Fast channel defaults: HF typical and FT8 comparison

**Research note · 29 November 2026**
**Decision use:** choose defensible HF spread entries for Fast channel declarations and simulation presets; avoid presenting a borrowed parameter pair or synthetic control as a reception guarantee. This note complements the existing [FT8/Q65 design review](../algorithms-matrixModem/Fable-5.2/reviews/review-ft8-q65-design.md) and the project’s [HF typical channel findings](../../docs/channel-models.md#midlatitude-moderate-hf). It does not qualify Fast sensitivity or delivery probability.

## What the literature specifies

ITU-R Recommendation F.1487 defines representative HF modem-test channels as two independently fading paths with equal mean attenuation, equal frequency spreads, and no frequency shifts. Its *differential time delay* is the delay between the paths. Its *frequency spread* is the two-sided (2\sigma) width of a Gaussian Doppler spectrum, containing 68% of the power. The standard’s mid-latitude cases are 0.1 Hz / 0.5 ms (quiet), 0.5 Hz / 1 ms (moderate), and 1 Hz / 2 ms (disturbed). These are named test conditions, not universal bounds on propagation. ([ITU-R F.1487, Annex 1 and Annex 3](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I!!PDF-E.pdf))

Franke, Somerville, and Taylor describe FT8 as a 15-second weak-signal protocol for HF and other amateur bands and report simulations using ITU HF models. Their channel model uses two independently fading paths with equal mean attenuation and frequency spread. Their performance table provides four FT8 channel points relevant here:

| QEX test condition | Frequency spread | Differential delay | FT8 threshold without AP | With maximum AP |
|---|---:|---:|---:|---:|
| Mid-latitude quiet | 0.1 Hz | 0.5 ms | −20.0 dB | −22.4 dB |
| Mid-latitude moderate | 0.5 Hz | 1 ms | −18.8 dB | −22.1 dB |
| Mid-latitude disturbed | 1 Hz | 2 ms | −18.6 dB | −22.1 dB |
| High-latitude moderate | 10 Hz | 3 ms | −8.6 dB | −18.9 dB |

The thresholds are SNR in 2,500 Hz, using the paper’s WSJT-X 2.1 decoder and its stated simulation procedure; “AP” means a priori message information available during a QSO. They are not portable Fast receiver thresholds. The article says delay had little effect for its tested cases because path delays were small relative to FT8’s 160 ms symbol duration, while Doppler spread relative to FT8’s 6.25 Hz tone spacing was the main factor in degradation. In Figure 7's no-AP simulation, the 10 Hz high-latitude moderate curve plateaus near 0.66 decode probability as SNR rises: report this as a decode ceiling for that decoder/channel condition, not merely a finite sensitivity penalty. The article did not test the F.1487 low-latitude disturbed (10 Hz / 6 ms) or high-latitude disturbed (30 Hz / 7 ms) cases. ([Franke, Somerville & Taylor, “The FT4 and FT8 Communication Protocols,” *QEX*, July/August 2020, §§1, 4, 8, Table 6, Fig. 7](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf))

Thus **“FT8 designed for” does not identify one exclusive spread-and-delay pair**. The paper documents several tested channel classes. The implemented additional dropdown entry is **FT8 tested · 1 Hz / 2 ms**, the explicit mid-latitude disturbed test point. HF typical at **0.5 Hz / 1 ms** is already the paper’s mid-latitude moderate point. Calling either pair an “FT8-equivalent channel” without naming the ITU class risks implying the wrong scope.

## Mapping to the Fast simulator

The project guide calls 0.5 Hz / 1 ms **HF typical**, F.1487 mid-latitude moderate. The initial inspection at baseline `5b18e000a359911e5a40a777cd8ffccdb35be145` found that Fast exposed only bounded spread presets in its GUI, even though its native simulator already defined fixed and Gaussian spread laws. In the current implementation, the Fast Doppler/delay dropdown exposes HF Typical and adds **FT8 tested · 1 Hz / 2 ms**. Both select Gaussian evolution: two independent, equal-mean-power diffuse path gains centered at zero, one direct and one delayed by the selected differential delay. The GUI carries that law into the receiver declaration as well as the simulated channel. Both receiver frequency-bound admission and simulation band admission reserve ±3B for spectral tails, where B is the entered 2σ width. This is an engineering admission convention, not a hard spectral limit.

The named Gaussian entries are the project's channel-model mapping, with the
ITU frequency-spread convention retained as the control value; matching a
spread-and-delay pair alone does not imply equal receiver performance across
protocols. Their finite processes have spectral tails, so the configured
frequency width is not a hard spectral bound. In particular, a fixed ray
frequency separation of 0.5 or 1 Hz is not a Gaussian Doppler spread of the
same width.

The implementation facts are source-derived from [`include/datapump/fast/channel_assumptions.hpp`](../../include/datapump/fast/channel_assumptions.hpp), [`include/datapump/fast/simulation.hpp`](../../include/datapump/fast/simulation.hpp), [`src/fast/ssb_receiver.cpp`](../../src/fast/ssb_receiver.cpp), [`src/fast/simulation.cpp`](../../src/fast/simulation.cpp), [`src/gui/fast/controller.cpp`](../../src/gui/fast/controller.cpp), and [`src/channel_spread.hpp`](../../src/channel_spread.hpp). Preset changes and matching channel-law selection do not establish Fast sensitivity or complete-receiver qualification.

## Selective amplitude modulation

The QEX FT8 channel model describes amplitude and phase evolution through its independently fading complex paths; it does not specify a separate frequency-selective amplitude-modulation percentage. The Fast selective-AM control is a distinct synthetic operator: three overlapping spectral regions with bounded time-varying perturbations and frequency correlation set by the selected spacing. “Each 65%” sets both slow and fast perturbation depths to 0.65. It is not a measured total envelope range or a standard HF/FT8 channel parameter. The existing [Robust channel-model note](../../docs/channel-models.md#midlatitude-moderate-hf) likewise says no additional-AM percentage follows from the cited measurements.

For the **FT8 channel fading** selection, the implemented mapping applies **zero additional synthetic perturbation**. The GUI accepts it only alongside HF Typical or FT8 tested Gaussian spread; Gaussian multipath supplies the fading and frequency-selective path sum represented by this channel mapping. The control is a label for that mapping, not an additional AM percentage. Stacking Fast’s unrelated selective perturbation would define an additional stress channel with no FT8 parameter match. Slow, fast and Each percentages remain available for explicitly selected stress testing. This choice does not remove acoustic equalization or other receiver resilience, and it does not claim that HF fading is absent when no extra synthetic AM is applied.

## Recent evidence and limits

Ji and Wu’s 2026 *Sensors* paper applies ITU-R Watterson channel models to HF time-of-arrival tracking. It reports that conventional single-path delay tracking can lock to a stronger delayed path, while its proposed path-separation and independent-tracking method improves delay estimation in simulations and a Xi’an–Ürümqi field study. This is relevant caution about multipath observability and receiver assumptions; it is a TOA-estimation study, not a Fast or FT8 decoding evaluation, so it supplies no preset threshold or FT8 performance claim. ([Ji & Wu, “High-Precision Time-of-Arrival Estimation in HF Sensor Networks via Multipath Separation and Independent Tracking,” *Sensors* 26(5), 1640, 2026](https://doi.org/10.3390/s26051640); [full text](https://pmc.ncbi.nlm.nih.gov/articles/PMC12986613/))

The literature-backed parameter mapping is useful for organizing channel tests, but Fast’s acquisition, coherent tracking, coding, and complete-file behavior differ from WSJT-X FT8. The QEX delay-insensitivity result belongs to FT8 at its 160 ms symbol duration; it is not proof that delay is benign for Fast’s coherent receiver. Any claim that Fast handles the new settings requires complete Fast tests under the selected statistical channel, including delay, Doppler evolution, fading nulls, SNR, and receiver work. Include cases that test weak channel observability and channel variation within receiver estimation/tracking intervals. Preserve failures and report exact simulator law, seed, waveform configuration, and receiver result. No such Fast sensitivity qualification is established by this note.

## References

1. S. Franke, B. Somerville, and J. Taylor, “The FT4 and FT8 Communication Protocols,” *QEX*, July/August 2020, pp. 7–17. [Primary article](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf).
2. ITU-R, Recommendation F.1487, *Testing of HF modems*, 2000. Annex 1 defines the Gaussian spread convention; Annex 3 lists representative latitude and disturbance classes. [Official recommendation PDF](https://www.itu.int/dms_pubrec/itu-r/rec/f/R-REC-F.1487-0-200005-I!!PDF-E.pdf).
3. Q. Ji and H. Wu, “High-Precision Time-of-Arrival Estimation in HF Sensor Networks via Multipath Separation and Independent Tracking,” *Sensors*, 26(5), 1640, 2026. DOI: [10.3390/s26051640](https://doi.org/10.3390/s26051640).

## Later GUI default and public FSK v2 correction — 29 November 2026

The preceding implementation discussion records the earlier choice of
mid-latitude disturbed **1 Hz / 2 ms** as the FT8 comparison entry. That choice
was documented but did not cover the user's later concern that this point could
be optimistic relative to other FT8-tested HF classes. The GUI now keeps
**HF Typical · 0.5 Hz / 1 ms** and **HF disturbed · 1 Hz / 2 ms**, and adds
**HF high-latitude moderate · 10 Hz / 3 ms** as the IC-7100 SSB default. The
10 Hz / 3 ms value is the QEX paper's named high-latitude-moderate comparison
condition from Table 6 and Figure 7; the reported no-AP decode curve plateaus
near 0.66, while maximum a-priori assistance changes that study's outcome.
Neither threshold nor plateau transfers to Fast. This default makes the
physical comparison point explicit; it is not a claim to reproduce all FT8
conditions, a universal atmospheric envelope, or successful Fast reception.
The earlier source description is retained above as history, not current GUI
state.

At 20 dB Expected SNR, the 10 Hz / 3 ms declarations, normal 100 ppm and
0.5-degree baseband phase assumptions, and the checked RF-zero/30-MHz-shift
cases, production Auto selects `4-62.5spacing_6.25rate-FSK`. Its partial-Gram
configuration result uses `J=2`, real rank 10, with `R` lower bound about
0.783 and competing-energy upper bound `C` about 0.100. These are
modulation-admission calculations; timing, acquisition, coded delivery and
physical quiet remain separate qualification questions. Detailed assumptions,
per-shift values and provenance are in the
[native FSK compatibility record](fast-fsk-compatibility.md).

The public FSK v2 peer identity now binds nominal logical processing sample
rate and a 44,100 Hz minimum native hardware rate. Both transmit and receive
enforce the public floor. Device rates and clocks may differ and are bridged by
the canonical native converter; a local capture hint may raise the local floor
but does not change peer identity. Both peers must match the nominal FSK
processing rate. An FSK WAV input must carry that exact nominal rate; mismatch
is rejected rather than silently relabelled. QAM WAV behavior is unchanged.
Pure profile/timing arithmetic, asymmetric 47-assertion halo and WAV mismatch
checks pass, along with the complete finite-window compatibility suite and
partial-Gram controls. They establish the stated configuration math and peer
contract only, not end-to-end timing or receiver performance. A generic
integration gate failed at the 25 boundary for a nonrepresentable interior.
The source-reviewed adjacent-knot correction passes its isolated component
check (337 assertions), while canonical receiver integration remains pending.
per-profile saved-draft restoration remains preserved. No source citation or
earlier channel finding in this note is superseded or removed.

## Later native sample-rate clarification — 29 November 2026

The preceding description of differing hardware rates being bridged by a
canonical converter records the earlier public-contract understanding. The
current FSK contract keeps nominal `wireFs` immutable in peer identity and
reports native capture at its actual `actualFs`; it does not rewrite the
capture stream to the nominal rate. FSK WAV input must still match `wireFs`.
Conversion and filter effects are separate geometry inputs. A later pure
shared-reference check selects 16-wide at 20 dB, B=10 Hz/D=3 ms for RF 0 and
30 MHz, and supports a 20 ms/J=1 raw-reference route at 44.1/48/96 kHz. The
converted 48 kHz route supports only 5 ms/J=2. This selector check is not a
matched before/after test of the earlier ordered SNR rejection. The 20.5 dB
screen belongs to that converted-48-kHz/rank-one alternative route; it is not
the current raw-wire public default gate. Neither calculation qualifies
physical hardware. See the maintained
[validation record](../../docs/validation.md)
and [native FSK compatibility record](fast-fsk-compatibility.md).
