# Can a reported FT signal fit the spacecraft output?

**Theoretical screen for calibrating traffic simulations, 20 December 2026.** A receiver can estimate the *minimum* satellite output that might explain an unusually strong report. A contradiction is worth investigating. Agreement is weak evidence because a shared transponder rarely assigns all of its output to one signal. This standalone [C++ calculation](calculations/spot-power-check.cpp) accepts numbers supplied by a researcher. It has no network, device, GUI or transmission control.

## Before doing arithmetic

1. Identify the receiver that actually made the estimate. A received message may contain the other station's report about a different transmission. A skimmer or a shared remote receiver may be observing on behalf of multiple people. Keep the antenna, transverter, recorder and timestamp of the actual receiver. Check footprint, operating mode, downlink frequency and UTC before testing power. A path between two published ground grids is **not** the slant range.
2. Use the power of the linear transponder in that mode. The [power evidence table](pass-link-budget.md#what-published-power-figures-mean) distinguishes nominal, peak envelope, beacon and unknown output. Bound the total output generously, including rating uncertainty. PEP may serve as an optimistic upper bound on average power for the same physical configuration. A specification alone does not prove a hard bound on current behavior. If the source gives directional EIRP directly, use the corresponding watts and zero additional spacecraft gain. Never count EIRP and antenna gain twice.
3. Estimate the shortest plausible range, largest plausible gains toward one another, lowest credible system temperature and least unavoidable loss over the measured interval. Account for receiver grid extent, ephemeris age, time uncertainty, antenna pattern, polarization and pointing. Gain means gain in that direction, in dBi. A vertical antenna may have a deep zenith null. A low-noise preamplifier affects system noise and cannot simply be added as antenna gain. Treat gains and temperature at a consistent reference plane. If the necessary bounds are missing, record **unknown**. Test alternative assumptions separately.
4. Confirm the report convention. The [WSJT-X user guide, §7.1](https://sp9jcn.fapr.net/wsjt-x/wsjtx-main-2.2.0_en%20%28USLetter%29.pdf#page=39) specifies 2500 Hz. The [FT4/FT8 paper](https://wsjt.sourceforge.io/FT4_FT8_QEX.pdf#page=5) uses this bandwidth for sensitivity comparisons. Decoder estimates are imperfect and version-sensitive. [WSJT-X 2.2 release notes](https://sp9jcn.fapr.net/wsjt-x/wsjtx-main-2.2.0_en%20%28USLetter%29.pdf#page=3) describe an FT8 saturation and bias change. Calibrate against injected signals in the same receiver, gain, filter, AGC, interference and decoder configuration when possible. Using 50 Hz instead of 2500 Hz for the same numerical report understates required power by 16.99 dB. Do not feed a peak-bin waterfall value or an RST readability report to this screen.
5. Combine only **distinct carriers present throughout the same measurement interval**, seen by the same receiver with common bounds and a common total output pool. Verify time alignment and comparable averaging. A partly overlapping pair of slots does not satisfy this test. Deduplicate repeats, mirrors, and multiple observations of the same signal. Do not sum across a pass, across geographical receivers or across alternating modes. Signals at different frequencies can share the budget if the input frequency and gain/loss bounds are conservative for all of them.

## Derivation and interpretation

For slant range in metres and frequency in Hz, free-space loss is
\(L_f=20\log_{10}(4\pi f\rho/c)\), following [ITU-R P.525-5 §2.3](https://www.itu.int/dms_pubrec/itu-r/rec/p/R-REC-P.525-5-202411-I%21%21PDF-E.pdf#page=5).
Let \(G_s,G_r\) be upper gains in dBi, \(L_o\) minimum additional loss in dB, \(T\) minimum system temperature in K, \(B\) reference bandwidth in Hz and \(P\) the assumed upper total output in W. The most favorable thermal downlink alone gives

\[
 S_{\rm ceiling}=10\log_{10}(P)-L_f-L_o+G_s+G_r-10\log_{10}(kTB).
\]

Here \(k=1.380649\times 10^{-23}\,\mathrm{J/K}\). Ignoring uplink noise, competing users, backoff and forwarded noise deliberately favors the report. See the [transparent relay budget](pass-link-budget.md#physical-model) for the fuller propagation model. An allowance \(A\ge0\) dB covers possible report overestimation, rounding, constructive propagation and remaining model uncertainty. Do not charge uncertainties twice. This allowance is a sensitivity parameter until measured, with no claimed confidence level. For simultaneous reports \(s_i\) in dB, compare

\[
 P_{\min}=kTB\;10^{(L_f+L_o-G_s-G_r-A)/10}\sum_i10^{s_i/10},
 \qquad D=10\log_{10}(P_{\min}/P).
\]

The output score \(D\) is excess required power in dB. Its sign has meaning **only under the supplied bounds**. A positive result labels a case for review. A nonpositive result means it fits this optimistic test. A missing value yields unknown. Keep ambiguous cases available, with their assumptions and provenance. Revisit swapped reporting direction, receiver sharing, frequency translation, simultaneous signals, clipping, decoder estimator bias, grid error, time tags, multipath enhancement and incorrect satellite assignment. Do not turn the score into a spacecraft identification, a transmit veto or a way to count contacts. Weak reports have no comparable hard lower bound from a shared transmitter's nameplate rating.

## Reproducible examples

From the repository root with a C++20 compiler, build outside the checkout. Arguments in order are downlink MHz, minimum km, maximum total W, maximum spacecraft and receive dBi, minimum K, minimum other loss dB, reference Hz, allowance dB and one or more simultaneous SNRs in dB. Quote a question mark for missing metadata. The process exits 0 for all three classifications and 2 for malformed input.

```sh
g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Werror \
  _ref/satellite/Astra-6.3/calculations/spot-power-check.cpp -o /tmp/dp-spot-power-check
/tmp/dp-spot-power-check 435.64 1300 5 0 '?' 500 3 2500 0 +4
/tmp/dp-spot-power-check 435.64 1300 5 0 0 500 3 2500 0 -10
/tmp/dp-spot-power-check 435.64 1300 5 0 0 500 3 2500 0 +4
/tmp/dp-spot-power-check 435.64 1300 5 0 0 500 3 2500 0 +20 +20 +20
/tmp/dp-spot-power-check 435.64 1300 5 0 0 500 3 2500 3 +20 +20 +20
/tmp/dp-spot-power-check 435.64 1300 5 0 10 500 3 2500 0 +20 +20 +20
```

[OscarWatch's RS-44 group on 11 December 2026](https://oscarwatch.org/spots/passes/1158) lists a −10 dB median and a +4 dB station maximum among 566 reports from seven reporters. Neither value establishes that receiver's range, antenna, noise temperature, signal share or simultaneous loading. Accordingly, the actual power assessment is **unknown**. The numbers supply two separate levels for sensitivity exercises. The historical 5 W figure comes from [Radio Amateurs of Canada, November/December 2023, p. 24](https://www.rac.ca/mivahih/2023/10/November2023TCA-medium.pdf#page=26). All other bounds here are scenarios. Three +20 dB signals are a constructed stress case.

| Receive dBi | Allowance dB | Report(s) dB | Unpadded ceiling dB | Minimum W | Excess dB | Result |
|---:|---:|---|---:|---:|---:|---|
| ? | 0 | +4 | — | — | — | unknown |
| 0 | 0 | −10 | 24.11 | 0.0019405 | −34.11 | within |
| 0 | 0 | +4 | 24.11 | 0.048743 | −20.11 | within |
| 0 | 0 | +20 × 3 | 24.11 | 5.8215 | +0.66 | review |
| 0 | 3 | +20 × 3 | 24.11 | 2.9177 | −2.34 | within |
| 10 | 0 | +20 × 3 | 34.11 | 0.58215 | −9.34 | within |

These outputs show why a 0.66 dB overrun in one speculative model is poor evidence for discarding a real report. Doubling the range to 2600 km quadruples the −10 dB case to 0.007762 W. A 10 dB gain change alters required output tenfold. Where the equipment is known, compare individual, deduplicated, geometry-corrected records by receiver class. Retain unknown-equipment and questionable cases in separate sensitivity runs. An ordinary decode-compatible report supplies no evidence for how often the channel was empty or a transmission went undetected. See [LEO spot sampling](leo-spot-sampling.md), [GEO sampling](spot-sampling.md) and [traffic power](traffic-power.md).
