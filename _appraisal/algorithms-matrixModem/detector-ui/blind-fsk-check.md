# Blind Matrix FSK capture checks

These commands exercise the native receiver on composite 3,200 samples/s IQ. Build the detector mockup in Release using the [mockup instructions](README.md).

```sh
/tmp/matrix-detector-ui-build/matrix-detector-mockup --check-blind-fsk
/tmp/matrix-detector-ui-build/matrix-detector-mockup --measure-blind-fsk
```

The receiver gets the public Helper search bounds, a DATA band derived from public radio settings, a provisioned Matrix key and starting-ordinal menu 40–47, and a delay and spread assumption. Each generated record spans 71.68 s, with an independently positioned, fractional burst and noise before and after it. The source supplies two distinct 10-bit words at consecutive ordinals, and its optional Helper can start earlier. Seeded receiver LO phase, carrier offset, carrier drift, sampling clock error, and the selected channel affect the composite recording. The receiver call has ended before the evaluator reads the actual Helper onset, DATA onset, ordinal, words, and emitted signal support. Initial Helper readiness and DATA acquisition report separate support boundaries. The receiver can use the Helper frequency and phase estimate when ready. It must find DATA timing from DATA evidence.

## Deterministic checks

- A flat 42 dB DATA block energy-to-noise fixture begins DATA after about 6.4 seconds, with a first ordinal of 45, and separate timing, clock, frequency, and phase errors. Start the Helper 1.913 seconds early, then repeat the same drawn DATA and channel with the Helper 0.271 seconds early. Require both independent onset estimates and the same correct DATA verdict, with both words in chronological slots 0 and 1, no extra word, and completion in slot 3 after two fully scored quiet slots. The word and signal-end expectations apply only within the evaluator.
- Start flat, 42 dB FSK DATA with Helper off after about 9.1 seconds. Its independent source uses nonzero carrier offset, drift, and sample clock error and a different ordinal and payload. Require the same complete DATA outcome with no Helper report.
- Superpose a separate Helper pair with +1.49 Hz carrier offset on a 24 dB DATA-only recording with +0.29 Hz offset and slight drift. Use the same protected DATA band and receive clock. The injected pair comes from a separately seeded, linear source with its own phase, subtracting its matched silent IQ so that the combined recording retains the one DATA recording's receiver noise. The pair ends before DATA and overlaps the first word. Require both DATA words and physical completion on this identical IQ with assistance enabled and disabled, an actual aided scoring attempt when enabled, and the same DATA onset and ready sample from both routes.
- Suppress wanted signal amplitude to `1e-4` over the first 2.56 s of a 28 dB flat, Helper-off burst and recover over one 160 ms tone with a raised cosine. Use the same receiver noise as the unfaded draw. Feed the same impaired IQ to the blind path and to the native coherent long receiver with exact configured onset and ordinal, real 64-sample guard, zero clock offset and carrier offset, and cutoff 22. Compare both words and physical completion. This isolates the cold acquisition cost under a deep edge fade from the available DATA decoding evidence.
- Retain the same IQ and truncate twice, first 0.6 and then 1.4 DATA-slot durations after the nominal burst. Require exact agreement of every earlier supported receipt with the whole capture, including score and ready index. Require both real DATA words and no completion in either truncated capture. A crop starting four seconds into active emission can recover the still-supported second word and complete after its real quiet suffix. A crop starting thirteen seconds into emission has no complete word and must not acquire DATA or close.
- Run the whole IQ with an incorrect key and run an independently rendered waveform whose starting ordinal is 53, outside the receiver's unchanged menu. Require no DATA timing, admission, or completion. For the wrong key, the Helper onset and readiness must remain equal. For the ordinal control, the Helper must still be found.
- Noise only and single pilot controls must not acquire the Helper pair. Pair-only and full beacon controls must acquire the Helper without reporting DATA timing, an ordinal, a word, or completion.
- Verify the order and input support of every ready index, including independent Helper observations and completed receipts. A full DATA outcome requires a DATA onset estimate within 100 ms of the injected DATA direct-path onset. The completion ready index must allow two full slot durations beyond the true modeled emission support, with the same 100 ms tolerance for estimated alignment and waveform support.

## Bounded diffuse measurement

The predeclared budget is six distinct DATA seeds with two cases per seed, one linked Helper-removal comparison using the first moderate seed, and six separate held-out no-DATA controls. The exact seeds, command, timing, radio and waveform settings are in [the check source](blind-fsk-check.cpp). DATA arrival varies between about 2.8 s and 16.3 s, with different Helper lead times. Fractional signal timing, LO phase, signed carrier offset and drift, sender ordinal, and both word values vary. All diffuse trials use 26 dB block energy-to-noise before instantaneous fading, a 10 W CW power reference, and 20 mW active FSK. This is a normalized sample-domain experiment. An RF link-budget claim additionally needs measured path loss, actual receiver noise density, frontend behavior, power, and antennas.

| Paired DATA stratum | Channel | Fixed comparison |
| --- | --- | --- |
| Moderate, three seeds | Two independent diffuse rays with 0.5 Hz full two-sigma width and 1 ms excess delay | Cover disabled versus integrated cover power ten times the active FSK power. Verify identical leading noise and changed composite IQ. Integrated cover power and cover power in a tone detector bin are separate quantities. |
| Moderate, first seed only | Same diffuse rays, DATA waveform, clock, carrier, and noise as the first uncovered moderate capture | Remove both pilots and the auxiliary waveform, retaining the same protected DATA frequency allocation. |
| Adverse, three seeds | Two independent diffuse rays with 0.8 Hz full two-sigma width and 2.5 ms excess delay. Receiver assumes 2 ms. | White noise and linear ADC versus complex AR(1) noise with coefficient 0.58, separate 103 Hz CW interference at 0.1 times the receiver sample noise power, and an I/Q rail at 0.32. Verify that clipping occurs. The paired stress deliberately combines the three impairments. |

Run all held-out controls before evaluating DATA. They include four adverse colored/clipped backgrounds (noise only, single pilot, pair only, and a full beacon), one covered moderate full beacon, and one linear adverse full beacon. Log the largest fine DATA score relative to its branch cutoff scale. If the coarse search produces no admissible proposal, no fine score is available. Acquisition and ordinal scoring use the receiver's fixed defaults throughout. These controls do not provide enough trials to choose or certify a false-alarm threshold.

## Readout

Report Helper proposals, Helper edge timing, DATA proposals, DATA timing, correct ordinal, both correct words, and full completion separately. Report false closures even when the receiver had some correct DATA, and report any accepted slots on no-DATA input. The displayed onset, frequency, drift and clock errors use source truth only to evaluate the receiver's output. Clock reliability is the receiver's own declaration. Timings include receiver wall time and process CPU time around the receive call, with TX waveform construction and channel synthesis excluded. These development samples characterize the declared normalized channel fixtures. Field sensitivity needs measured RF conditions, and a streaming computational ceiling needs continuous-service checks.

## Local Release results

The November 28, 2026 checks used the native source subsequently recorded in commit
`3afa5a2dbf1f8439197009de4337d2c64983b066`, built with GCC 14.2.0 and CMake Release
against the repository's FLTK build. The tested executable's SHA-256 was
`f854506f41216c661c6695e66cf4dcc85740f1fe0d1ade9c68b8db6617a3b237`.
The retained results below cover `--check-blind-fsk`, `--measure-blind-fsk`,
the complete 14-target CTest suite, and `xvfb-run -a ... --check-ui` on that same
executable. These checks ran locally. The documentation update preserves their
results without repeating the experiments.

The Release build passed all 14 mockup CTest targets. The bounded measurement on an AMD Ryzen 5 PRO 5650U ran the four preregistered three-capture groups, the linked Helper-removal case, and the six held-out controls. In an early deterministic integration run, noise alone, a single pilot, a pilot pair and the full beacon each admitted a false DATA word and subsequently declared closure. Their normalized fine score ratios were 1.178–1.217 against the provisional 1.150 multiplier. The measured implementation estimates the coarse noise floor within the searched band and accumulates evidence across the DATA block. The four original deterministic controls and six held-out diffuse controls yielded zero DATA proposals and zero closures in the final build. Measure false completion after the entire capture because an early false DATA decision can become a false completed message after later real quiet.

| Channel and treatment | Helper and DATA within 100 ms | Correct ordinal and both words | Both words and physical completion | False closure | Receiver CPU for group |
| --- | ---: | ---: | ---: | ---: | ---: |
| Moderate, uncovered | 3/3 | 3/3 | 3/3 | 0/3 | 3.365 s |
| Moderate, +10 dB integrated cover | 3/3 | 3/3 | 3/3 | 0/3 | 3.349 s |
| Moderate, first seed with Helper removed | DATA 1/1 | 1/1 | 1/1 | 0/1 | 0.399 s |
| Adverse, white and linear | 3/3 | 3/3 | 3/3 | 0/3 | 3.495 s |
| Adverse, colored and clipped with CW interference | 3/3 | 3/3 | 3/3 | 0/3 | 3.538 s |

The largest coarse acquisition score in the six diffuse no-DATA controls was 6.448, below the 8.5 cutoff. Two beacon controls reported a tracked pair without a verified Helper edge. Across the 13 DATA captures the largest absolute DATA arrival error was 17.18 samples (5.37 ms), with DATA evidence ready 10.884–11.402 s after onset and physical completion at 41.239–41.608 s. The adverse ADC treatment clipped 5.0–5.9% of all complex samples across the fixed record, including background. The clock fit declared reliability in three DATA captures, where reported clock errors were 35–49 ppm in magnitude. The paired cover and ADC treatments lowered the DATA fine margins and preserved the full outcomes in these draws. Removing the Helper on the matched moderate seed preserved both words, the +1.92 sample onset error, and the DATA and completion ready samples. Receiver CPU per successful 71.68 s record was 0.399–1.894 s. The six full no-DATA searches used 1.352–2.622 s each. These ranges report offline processor work for one capture and omit TX synthesis and channel rendering.

The wrong-carrier fixture stayed complete with the same DATA onset and readiness when assistance was disabled or when four aided alternatives were evaluated. The 28 dB edge-fade fixture recovered both words and physical completion on the blind and known-calendar paths, using identical IQ. The blind DATA onset error was +3 samples (0.94 ms), with the first receipt ready 11.110 s after DATA onset. The known-calendar matched first-word coherent score was 333.919 against its cutoff of 22. The tested edge fade leaves substantial whole-word evidence. Near-threshold comparisons need several matched fade placements and an independently calibrated false-alarm budget for the full search.

The native GUI check passed with Helper off, Helper on, and beacon only. The
Helper-off and Helper-on replays estimated DATA onset at 2.521 s and 2.522 s,
respectively, and released the acquisition result at about 13.53 s of the capture
timeline. Beacon-only playback retained its observed FFT through timeout and
reported no DATA timing or completion. The existing RX fixture, real-time TX,
configured-calendar replay, power and history checks also passed. Playback of the
complete fitted trace took 3.04 s with the default three-second replay setting.

`Simulation (fastest)`, `--simulate`, and its `--simulate-blind` alias use blind
FSK with Helper Off by default. `Simulation (configured calendar)` and
`--simulate-configured` expose the earlier conditional comparison. The tested
replay charges filtering, preparation, coarse search, rejected attempts and fine
scoring before displaying their decisions. The fixed observation, initial-ordinal
menu and finite time/frequency search remain prototype limits. These results leave
rare false alarms, near-threshold reception, multi-day blind acquisition and
sustained receiver service unqualified. [Simulation controls and scope](README.md#blind-fsk-acquisition)
