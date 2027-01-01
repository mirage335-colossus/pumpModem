# Data Pump · Matrix and Fast Modem link planning

**Operator and AI reference · Data Pump 001_00 · numerical examples from 15232636 · 18 December 2026**

Satellite operating guidance updated 23 December 2026. The original numerical examples retain their stated scope.

This standalone guide covers technical feasibility. **Operating decisions belong to the operator.** The most useful advice depends on what needs to get through, who can receive it and how much time is available. Numerical examples describe the stated conditions. The operator's measurements and priorities take precedence.

**Quick access** · [Distress and urgent traffic](#distress-and-urgent-traffic) · [SSB satellites](#an-occasional-ssb-satellite-pass) · [Quiet acoustic messages](#quiet-acoustic-messages)

[Choose a modem](#choose-a-modem) · [Calculate the link](#calculate-the-link) · [Matrix Auto](#matrix-auto) · [Fast Auto](#fast-auto) · [Message time](#message-time) · [Field cases](#field-cases) · [Check reception](#check-reception)

**Lookup** · [Matrix settings](#matrix-settings) · [Channel declarations](#channel-declarations) · [Fast settings](#fast-settings) · [Evidence and limits](#evidence-and-limits)

## Choose a modem

| What matters most? | Options worth comparing | What can change the choice? |
|---|---|---|
| A few words through extreme loss, fading or uncertain tuning | **Matrix Auto**. It searches for keyed patterns of tones and can spend a long time on one word. | Can the receiver search the full uncertainty in real time? Will the message **and quiet** fit? |
| A larger message or file over a stable audio or radio path | **Fast**. It trains, acquires lock and sends blocks with error correction. | Will training, padded blocks and termination fit? Can the channel stay usable throughout? |
| A short speaker-to-microphone message | **Matrix** may reach farther or work at a lower volume. **Fast Short acoustic** can finish sooner as the message grows. | Audible time, room noise, echoes and the lowest level that delivers reliably. |
| A brief SSB satellite pass | **Matrix** may work with omnidirectional antennas. Higher-rate **Fast** settings may need directional gain. | The weaker leg, antenna pattern, Doppler tracking, shared power and time to finish. |

The modems cannot talk to each other. Matrix sends **10 bits per DATA word** using frequency-shift keying (FSK). Fast can use a single carrier with quadrature or amplitude/phase modulation (QAM or APSK), parallel subcarriers (OFDM), or single or parallel FSK. Both ends configure the protocol in advance. **Console Auto uses declarations.** It cannot hear the path, negotiate with the other station or set physical RF power. The separate [Matrix Satellite planner](docs/matrix-satellite.md#choosing-tx-power) can command the radio's RF setting for an operator-authorized send.

### Talking through a link

A quick question may need only a setting or an estimate. For an unfamiliar path, it can help to compare a couple of options and explain what would favor each. The topics below are prompts to draw on in any order.

- **Traffic and time.** Message size, reliability, time to deliver and whether a reply needs to fit. A byte or word count often suffices. Private keys stay with the operator.
- **Path and equipment.** Direct or relayed path, frequencies, sidebands, filters, antenna gains, available power, clocks and receiver capacity.
- **Signal and variation.** Received SNR and its measurement bandwidth, or DATA power, loss and noise density. Fading, echoes, Doppler, clock error and propagation time matter in different ways.

With incomplete information, a range or a conditional answer can still be useful. The best follow-up question is often the one that would change the choice of modem or settings. For an operating plan, useful details include what the peers need to match, expected completion time and a practical fallback. In a time-critical contact, what works immediately may matter most.

## Calculate the link

Use one reference plane, usually the receiver input. Estimate **each direction** separately. A reply may have a different limiting receiver. Use dBm for absolute power, dB for ratios, dBm/Hz for noise density and dB-Hz for carrier power divided by noise density (C/N₀).

```text
Ptx (dBm)      = 10 log10(DATA milliwatts) = 30 + 10 log10(DATA watts)
Net loss (dB)  = propagation loss + feed, polarization and other losses − both antenna gains
Pr (dBm)       = Ptx − net loss
N₀ (dBm/Hz)    = noise power in B (dBm) − 10 log10(B in Hz)
C/N₀ (dB-Hz)   = Pr − N₀ = SNR in B (dB) + 10 log10(B in Hz)
SNR in B₂ (dB) = SNR in B₁ + 10 log10(B₁ / B₂)
```

- Use mean power **during DATA**, with actual amplifier backoff. Include line losses and antenna gains once. If starting from EIRP, the transmit antenna and feed are already included. For free space, use `32.45 + 20 log10(km) + 20 log10(MHz)` dB, following [ITU-R P.525](https://www.itu.int/rec/R-REC-P.525/en). Ionospheric paths, reflections and relays need their own loss estimates.
- Measure noise with no wanted signal, same gain and filter. For total signal-plus-noise reading `L` and noise-only reading `N` in dB, use `10 log10(10^((L−N)/10)−1)` for SNR. Near equality, small measurement errors dominate. Avoid automatic gain changes. A waterfall peak, S-meter report or decoder number without bandwidth cannot establish SNR.
- Bandwidth conversions assume locally flat noise and the same captured signal power. Use equivalent noise bandwidth. Interference, notches, clipping and FM demodulation can break that assumption. For Fast FM use measured **demodulated audio** SNR. At 290 K, −174 dBm/Hz is a thermal reference. Include receiver and site noise. Add independent noise powers in linear units.
- **Example.** At 1 mW and 140 dB net loss, `Pr = −140 dBm`. With `N₀ = −160 dBm/Hz`, C/N₀ is 20 dB-Hz, or **−13.80 dB in 2,400 Hz**. An SNR of +20 dB in that band would require 53.80 dB-Hz. Conversely, +5 dB in 500 Hz becomes −1.81 dB in 2,400 Hz.
- Double power for about +3.01 dB, multiply by ten for +10 dB. Reducing net loss or noise density by 3 dB buys the same budget as raising DATA power 3 dB. Keep fade reserve separate and count it once. If a candidate needs `C/N₀ = K` including reserve, `maximum net loss = Ptx − N₀ − K`. Replan after any change of band, spread, oscillator or waveform.

**Separate four effects.** A constant offset moves every tone. Slew changes that offset over time. Doppler spread broadens each tone. Differential delay smears symbols. One-way travel time instead shifts the arrival window. Use the [spread and clock tables](#channel-declarations) to describe them independently.

## Matrix Auto

### Reproducing the Matrix estimates

The following command reproduces the 14 MHz calculation used in the charts. The test uses **Console → Matrix**, Public Amateur, Text, FEC channel `0`, one quiet slot, default timing, no Helper, no hopping and matching epochs. The line works in **Link command** or at GUI launch. For a different path, substitute its actual link budget, frequency, clocks and spread.

```sh
./datapump-gui --modem matrix --tx-power 1mW --path-loss-db 140 --noise-dbm-hz -160 --extra-margin-db 3 --shift 14MHz --oscillator crystal --rf-oscillator ic-7100 --spread-preset hf-midlatitude-moderate --waveform auto --carrier auto --oscillator-environment auto --fec-channel 0 --fhss off
```

Expect **15.625 symbols/s, 62.5 Hz spacing, three copies, 6.144 s per word**, 1,550 Hz receive center and about ±14.25 Hz carrier search. Use the resolved rate, copies, hold and time. A base profile name such as `15.625-62.5` can remain visible when coded MFSK selects a different cadence.

For a source build, the native planner can quote the same case without sending or running a channel trial. This executable uses **dBm and Hz**.

```sh
./build/dev/matrix_simulation --link-auto --plan-only --tx-dbm 0 --path-loss-db 140 --noise-dbm-hz -160 --extra-margin-db 3 --shift 14000000 --oscillator crystal --rf-oscillator ic-7100 --spread-preset hf-midlatitude-moderate
```

Check `plan_fits=1`, `plan_cn0_db_hz`, `estimated_margin_db`, `fsk_rate_hz`, `copies`, `hold`, `word_seconds` and the planned lead-in. A rejected plan may still print diagnostic timing. Do not quote it as usable.

### How Auto chooses

1. **Compute available energy.** For continuous full-power DATA, block E/N₀ in dB is `C/N₀ + 10 log10(active seconds)`. The single-cell model starts at 26 dB for 64 flat cells and adjusts by `5 log10(cells/64)`. Spread, delay, position count, drift and detection losses change the target. Packed and rolling schedules account for actual emitted energy. Margin is available energy minus the model's requirement. It must cover the requested reserve.
2. **Remove incompatible choices.** Check carrier, passband, oscillator uncertainty, clock and motion search, delay and spacing, retune guards, workspace and supported tracking. Ordinary spacing must be at least twice the declared width. Each tone must last at least four times the excess delay. Even unlimited received power cannot repair a missing tone at the filter edge.
3. **Choose a reference.** Ordinary Auto compares 1, 2, 4, 8, 16, 32 or 64 copies where supported. Keep candidates within 15% of minimum estimated receiver work, then within 15% of the smallest remaining reference workspace. Prefer usable frequency diversity and short visits. Long rolling searches can accumulate energy over repeated visits when ordinary words fail.
4. **Compare coded MFSK.** Where eligible, try 32 positions spaced 62.5 Hz or 16 spaced 125 Hz. Test 62.5, 31.25, 15.625 and 6.25 symbols/s with integer copies 1–256. Prefer shortest qualifying scheduled word, then less energy, then faster cadence. If necessary try 3.125, 1.5625, 0.78125 and 0.390625 symbols/s. An already preferred reference changes only when both time and energy improve.
5. **Limit the cost.** Against a viable reference, normal time and energy allowances are each 6 dB (3.98×), rising to 9 dB (7.94×) if tone residence at least halves. Estimated work must fit the fast-link budget or stay within 15% of a more demanding viable reference. Reference-based workspace is capped at 2×. A failed reference time cannot disqualify a feasible alternative. Explicit waveforms, Sub9, wide/tuned capture and special motion models have separate rules.

A plan is a model result. Receiver admission on the actual machine and successful delivery are separate checks. Keep **Default (fastest)** for local processing unless diagnosing a problem. It does not select a different on-air protocol.

### Power, loss and time

**Native planner estimates** for the 14 MHz case above. Entries are **seconds per ten-bit DATA word**. Entries repeat as you move two rows down and one column right because each tenfold increase in power buys 10 dB of loss. Read down a column to see the cost of a weaker signal.

| Net loss dB | 1 mW | 10 mW | 100 mW | C/N₀ at 1 mW | One word + quiet at 1 mW |
|---:|---:|---:|---:|---:|---:|
| 130 | 0.512 | 0.512 | 0.512 | 30 | 1.024 s |
| 135 | 2.048 | 0.512 | 0.512 | 25 | 4.096 s |
| 140 | 6.144 | 0.512 | 0.512 | 20 | 12.288 s |
| 145 | 40.96 | 2.048 | 0.512 | 15 | 81.92 s |
| 150 | 353.28 | 6.144 | 0.512 | 10 | 11.78 min |
| 155 | 3,440.64 | 40.96 | 2.048 | 5 | 1.91 h |
| 160 | 88,080 | 353.28 | 6.144 | 0 | 2.04 days |
| 165 | 838,861 | 3,440.64 | 40.96 | −5 | 19.42 days |
| 170 | Rejected | 88,080 | 353.28 | −10 | No plan |

```text
1 mW · seconds per word · logarithmic scale, rounded positions
         1 s       10 s      100 s     1,000 s   10,000 s  1 day     10 days
         |---------|---------|---------|---------|---------|---------|
130 dB   < 0.512
140 dB   |       • 6.144
150 dB   |                        • 353
155 dB   |                                  • 3,441
160 dB   |                                                • 88,080
165 dB   |                                                          • 838,861
```

**Two useful crossings at 1 mW.** Increasing loss from 130.97 to 130.98 dB changes 0.512 to 1.024 s. At 165.81 dB the long plan reports 3.012 dB margin. At 165.82 it reports 2.9995 dB and fails the 3 dB request. These hundredths locate software boundaries. Real paths rarely justify that precision. Days of stable clocks, channel access and continuous reception are a separate feasibility problem.

### Spread, rate and time

Keep 1 mW, set loss to 125 dB (35 dB-Hz), change only spread. One copy throughout. Rate is 10 bits divided by word time, before quiet or source coding. Each bar segment represents about 2.5 bit/s.

```text
Preset                    Rate/s   Step Hz   s/word   DATA bit/s
None, HF best/typical/common 62.5    62.5     0.512    ████████ 19.53
HF moderate                  31.25   31.25    1.024    ████      9.77
HF worst                     31.25   62.5     1.024    ████      9.77
Aurora worst                 15.625 125       2.048    ██        4.88
Acoustic worst                6.25    6.25    5.120    █         1.95
```

At HF worst, 30 Hz spread requires at least 60 Hz spacing. A 7 ms delay requires at least 28 ms per tone, so 16 ms fails. At Acoustic worst, 35 ms delay requires at least 140 ms. At **138 dB loss**, HF worst instead uses 15.625/s with two copies (4.096 s) and Acoustic worst uses 6.25/s with 62.5 Hz spacing (5.120 s). Replan when the channel changes.

### Console starting points

These are **illustrative design examples** in the application, including an initial unmodified configuration. Replace the assumed loss, noise and clocks. Power here is a model input, never a recommendation to transmit at that level.

| Selection | DATA power | Loss dB | N₀ dBm/Hz | Reserve dB | Shift | BB / RF clock | Spread | Rate/s × copies | s/word |
|---|---:|---:|---:|---:|---|---|---|---:|---:|
| Initial | 2 mW | 130 | −137 | 10 | 14 MHz | Crystal / IC | HF common | 0.78125 × 209 | 8,560.64 |
| Acoustic | 1 W | 4.21 | −73.5 | 60 | 0 | Crystal / crystal | None | 62.5 × 1 | 0.512 |
| Sub9 | 50 mW | 109 | −89 | 3 | 0 | GPSDO XO / shared | Sub9 best | 0.0025 × 1 | 12,800 |
| EME | 1,500 W | 186 | −178 | 3 | 5.8 GHz | Crystal / GPSDO XO | EME focused | 62.5 × 1 | 0.512 |
| HF | 2 mW | 140 | −146 | 3 | 30 MHz | Crystal / IC | HF worst | 6.25 × 250 | 1,280 |
| VHF | 40 W | 200 | −174 | 3 | 144 MHz | Crystal / IC | HF best | 15.625 × 15 | 30.72 |
| UHF | 40 W | 200 | −174 | 3 | 450 MHz | Crystal / IC | HF best | 6.25 × 28 | 143.36 |

BB means baseband. IC means `ic-7100`. Auto waveform and no hops throughout. Carrier and oscillator environment use Auto except Sub9 fixes 8,125 Hz and both Sub9 and EME request verified lock. VHF and UHF each have **20.02 dB-Hz**. The same RF clock tolerance costs more hertz at UHF. Check the receive filter before assuming either example works.

## Fast Auto

### Choose the right SNR control

First pick the **physical audio path** in [Fast settings](#fast-settings). Select the measured spread and oscillators. In Console, start with a **Generous** tier at or below the credible lower SNR for the reference band. If it is disabled, check the failing bound. Selecting a higher SNR just to enable a choice can prevent acquisition.

| First selection in a fresh Console | Expected | Spread | RF shift | RF reference |
|---|---|---|---:|---|
| Audio cable | Generous 50 | None | 0 | Crystal |
| SSB | Generous 30 | HF best | 54 MHz | IC-7100 |
| FM | Generous 30 | HF best | 450 MHz | IC-7100 |
| Acoustic Bulk and Short | Generous 10 | Acoustic worst | 0 | Crystal |

The GUI starts in Fast by default, on Short acoustic. The launch selector `--modem` accepts only `matrix` in this build. Use `pump fast-…` subcommands for Fast CLI operation. Baseband is crystal, search margin 1×, Selective AM off. A stored declaration or forced OFDM policy may change the result or trigger a Tested fallback. **Tested** names a reference point. It carries no promise about a particular radio or every spread combination.

### How Fast chooses

1. Convert Expected SNR to C/N₀ using the profile band. Check the receiver assumptions, oscillator and tracking limits. Clean cable can use dense APSK/QAM. Stationary radio can use narrow OFDM bins. Motion can mix those bins, forcing wider spacing, different pilots, a tracked single carrier or FSK.
2. For Generous, allow for extra noise, imperfect response and missing carriers. Combine noise and residual error as powers. With declared SNR `S`, noise allowance `M` and signal/error ratio `E`, the working noise-plus-error ratio is `10^((M−S)/10) + 10^(−E/10)` before carrier losses.
3. Check usable tones, pilot timing, equalizer support for echoes, code rate, interleaving, acquisition and decoder limits. Lower order transmits fewer bits per symbol. A smaller code fraction adds redundancy. Deeper interleaving disperses short fades but can increase padding and latency. FSK banks divide available power among parallel groups.
4. Select a supported schedule. The planner uses fixed qualified choices for some channels and compares candidates for others. A higher SNR can select a larger block that takes **longer** for a tiny message. Check the actual estimate.

| Generous allowance | Noise M | Residual E | Base lost bandwidth | Additional loss by tier |
|---|---:|---:|---:|---|
| Audio cable | 4 dB | 51 dB, 54 for qualified dense cable | 0% | +1 percentage point at 0 dB and below |
| SSB | 4 dB | 51 dB | 5% | +5 points at 0 and below |
| FM | 4 dB | 51 dB | 0.1% | +1 point at 0 and below |
| Both acoustic | 7 dB | 19.6 dB | 20% | +20 points at 10, +40 at 0 and below |

Positive erased-carrier counts round up. **Baseline Generous** uses the Tested SNR and base allowances. Generous extends pre-DATA training by 20% for Short or 40% otherwise. Both peers must agree. The underlying preamble minimum is 3 s for the fast acoustic opening or ordinary Short, 20 s for ordinary longer profiles and 40 s for FSK, extended training, local QAM tracking or moving OFDM unless the fast opening applies. Actual schedules can be longer.

### Where sensitivity enters the decision

For ordinary single-carrier symbols at rate `R`, estimate `Es/N₀ ≈ C/N₀ − 10 log10(R)` in dB. Halving the rate adds about 3 dB per symbol at constant power, until channel motion, timing or other constraints intervene. OFDM shares power among carriers. Its FFT bin spacing alone cannot be used as the whole-link symbol rate.

These are **decoder model** values for symbol energy over noise density in dB. Enter the reference-band **SNR** in the software. The two numbers are different.

| QAM order / LDPC rate | 1/2 | 2/3 | 3/4 | 7/9 | 8/9 | 9/10 |
|---|---:|---:|---:|---:|---:|---:|
| 4 | 1.0 | 3.0 | 4.0 | 4.4 | 6.0 | 6.3 |
| 16 | 5.8 | 8.5 | 9.8 | 10.4 | 12.4 | 12.6 |

For higher orders the model uses `10 log10(2^(bits per symbol × code fraction) − 1)` plus 2.5 dB, or 4.65 dB for radio 64-QAM at 3/4 or higher. The planner also checks marker acquisition, pilot tracking and an optimistic Gaussian capacity bound. Some tracked 4-QAM and 16-QAM profiles require 20 and 26 dB respectively in 2.4 kHz. Narrow acoustic and fast radio tracking have separate checks.

The cable APSK catalog has 13, 16, 18, 19 and 24 bits/symbol with modeled reference floors of 35.93, 45.29, 51.84, 53.66 and 70 dB respectively. The lower orders are planner selections. Only the fixed 24-bit form has its own CLI switch. These candidate floors do not predict where Auto will switch.

### SNR and useful rate

**Native estimates using Console declarations.** Spread None on every profile, OFDM Auto, 48 kHz, default clocks and shifts above. Entries are approximate **encoded source bits/s** for a long stream. Each comes from `8 × 50,000,000 / estimated seconds`, a synthetic unsigned length for comparing rates. Real files require credentials. This length is neither a public text allowance nor a measured transfer. `—` means absent from the menu. `×` means offered but rejected for these assumptions.

| Expected in dB | Cable | SSB | FM | Acoustic Bulk | Acoustic Short |
|---|---:|---:|---:|---:|---:|
| Tested | 308,233 | 13,065 | 13,065 | 7,053 | 2,402 |
| Baseline Generous | 252,522 | 11,420 | 11,420 | 7,052 | 2,402 |
| Generous 60 | 248,940 | 11,420 | — | — | — |
| 50 | 217,209 | 11,420 | — | — | — |
| 40 | 172,264 | 11,420 | 11,420 | — | — |
| 30 | — | 8,076 | 8,999 | — | — |
| 20 | 43,843 | 4,372 | 4,372 | 7,052 | 2,402 |
| 10 | 12,561 | 1,362 | 1,997 | 3,254 | 1,201 |
| 0 | 430 | 24.15 | 24.15 | 165 | 81.12 |
| −10 | 24.15 | 3.98 | 3.98 | 16.21 | 7.97 |
| −20 | 3.98 | × | × | × | × |
| −30 | × | × | × | × | × |

**SSB at two spreads.** The same Generous menu can cross from many subcarriers to one. Dots show rounded logarithmic positions. Numbers are the estimates in bit/s.

```text
                   1       10      100     1k      10k
                   |-------|-------|-------|-------|
None      G30      |                              •    8,076   OFDM 256-QAM
          G20      |                            •      4,372   OFDM 16-QAM
          G10      |                        •          1,362   OFDM 4-QAM
          G0       |          •                           24   4-QAM, 125/s
          G−10     |    •                                  4   4-QAM, 15.625/s
HF best   G30      |                         •         1,545   OFDM 16-QAM
          G20      |                      •              699   OFDM 4-QAM
          G10      |          •                           24   4-QAM, 125/s
          G0       |        •                             12   4-QAM, 64/s
          G−10     × rejected
```

### Fast admission by spread

Lowest **named Generous dB** admitted by the same native planner when only spread changes. Higher listed tiers for each profile, Tested and Baseline passed these configuration checks. A dash means the Console omits that combination. Treat these as **menu limits for this setup**, never as measured decodability thresholds.

| Spread | Cable | SSB | FM | Bulk | Short | SSB Tested waveform and long bit/s |
|---|---:|---:|---:|---:|---:|---|
| None | −20 | −10 | −10 | −10 | −10 | OFDM 1024-QAM · 13,065 |
| Sub9 best or moderate | — | 0 | — | 0 | 0 | OFDM 64-QAM · 2,242 |
| Sub9 worst | — | 10 | — | 10 | 10 | OFDM 4-QAM · 100 |
| HF best | — | 0 | 0 | 0 | 0 | OFDM 64-QAM · 2,242 |
| HF typical | — | 10 | — | 0 | 0 | OFDM 4-QAM · 699 |
| HF common | — | 10 | — | 10 | 10 | OFDM 4-QAM · 699 |
| HF moderate or worst | — | 10 | — | 10 | 10 | Four binary FSK pairs · 8.30 |
| Aurora best or worst | — | 10 | — | 10 | 10 | Four binary FSK pairs · 8.30 |
| EME focused | — | 10 | — | 10 | 10 | 4-QAM at 900/s · 284 |
| Acoustic worst | — | 20 | — | 10 | 10 | OFDM 4-QAM · 100 |

An SSB receiver at HF worst and Generous 10 gets a **single** binary FSK pair, about 2.08 bit/s long-term and 528 s for 64 encoded bytes. At Tested it gets four pairs, about 8.30 bit/s and 168 s. A spread name describes the channel model. It does not convert the Fast waveform into a Sub9 allocation or an EME tracking system.

### What the standalone CLI selects

These examples use `pump fast-info` with **numeric** `--expected-snr`, no spread, no overrides and 48 kHz. The CLI lacks the Console's Generous schedule and RF clock controls. Configure both ends with the same interface when equivalence cannot be verified.

| Profile | Numeric SNR in dB | Selected waveform or result |
|---|---|---|
| `wire` | 70 | 24-bit APSK, 6/7. Explicit `--cable-apsk` instead requests 5/6. |
| `wire` | 65 to below 70 / 62 to below 65 | 20-bit / 18-bit single-carrier QAM, 8/9 |
| `wire` | 25 to below 62 | Stationary OFDM 64-QAM, 8/9 |
| `ssb` | 62 / 30 to below 62 | OFDM 1024-QAM, 8/9 / single-carrier 64-QAM, 750/s, 3/4 |
| `ssb` | 20 / 10 / 0 | 4-QAM, 1/2 at about 2,182 / 1,093 / 109 symbols/s |
| `ssb` | −10 | No implemented waveform for this request |
| `fm` | 62 / 20 / 10 | OFDM 1024-QAM, 8/9 / 16-QAM, 8/9 / 4-QAM, 1/2 |
| `fm` | 3 to below 6 / 6 to below 10 | 4-QAM OFDM with 300–1,300 / 300–1,800 Hz band |
| `fm` | 0 | Direct Auto request unsupported |
| `acoustic` / `acoustic-short` | 25 / 22 | Interleaved OFDM 4-QAM, 1/2, 32,768 / 8,192 FFT |

Use the exact SNR in the planner when possible. Never interpolate across a rejection or map a Generous label to an identically numbered CLI argument.

## Message time

**Matrix.** A word has 32 logical selections. For the ordinary, non-hopping examples, `T = 32 × copies / effective symbols per second`. If using raw cell rate, multiply by cells per visit once. For `N` DATA words and `Q` quiet slots, allow `(N + Q) × T`. Add launch wait, any lead-in, switching, propagation and processing. Use the scheduled quote for dwell packing, ramps, holds and retunes.

**Airtime versus energy.** In the [14 MHz calculation](#reproducing-the-matrix-estimates), five words at 1 mW take 30.72 s of continuous DATA, or **30.72 mJ** at the transmitter output. One quiet slot brings elapsed time to 36.864 s. Increasing only the loss from 140 to 141 dB makes Auto choose five copies instead of three. The same five words and quiet now take 61.44 s.

**Fast.** The source is XZ-compressed. Training, source metadata, authentication, block padding, error correction, termination and playback drain all take time. A tiny increase can cross a coding-cycle boundary. Use the actual text or attachment estimate. Never divide a short original message by steady-state bit rate.

**Encoder test strings.** These fixed inputs make the byte and word counts reproducible. Texts of equal length can encode differently. Matrix includes one quiet slot, no lead-in. Fast uses unsigned CLI SSB at 20 dB, spread None. These are three independent timing examples. The 20 dB Fast column needs **53.80 dB-Hz** in 2.4 kHz.

| Exact text | UTF-8 bytes | Matrix words | Matrix 0.512 s/word | Matrix 6.144 s/word | Fast XZ bytes | Fast SSB time |
|---|---:|---:|---:|---:|---:|---:|
| `t` | 1 | 1 | 1.024 s | 12.288 s | 56 | 46.00 s |
| `fox` | 3 | 3 | 2.048 s | 24.576 s | 56 | 46.00 s |
| `Hello` | 5 | 4 | 2.560 s | 30.720 s | 60 | 46.00 s |
| `meet at noon` | 12 | 5 | 3.072 s | 36.864 s | 64 | 46.00 s |
| `all stations report at noon` | 27 | 11 | 6.144 s | 73.728 s | 80 | 46.00 s |
| `The quick brown fox jumps over the lazy dog.` | 44 | 27 | 14.336 s | 172.032 s | 96 | 46.00 s |

```text
Seconds to finish · one block ≈ 6 s           5 words    11 words    27 words
Matrix at 6.144 s/word   5  ██████              36.9
                        11  ████████████                    73.7
                        27  █████████████████████████████            172.0
Fast SSB, these texts only  ████████            46.0        46.0      46.0
```

At 6.144 s per word with one quiet slot, six words take 43.008 s and seven take 49.152 s. This crosses the illustrated Fast block time. At **62 dB** SSB, these same small texts take **61.02 s**. For **10,000 encoded bytes**, 62 dB takes 61.02 s and 20 dB takes 152.48 s. The better choice depends on size as well as link quality.

## Field cases

### Distress and urgent traffic

**Who is likely to hear and understand the message in time?** A station already listening on a known channel may be reachable immediately. A Data Pump transmission needs a compatible receiver with matching settings. If the listener is unknown, voice or another widely monitored mode may attract attention sooner.

For a brief opportunity, the most useful content is often the location, situation, assistance needed and a way to reply. A short Matrix message can suit a weak path to a prepared receiver. An existing Fast link may carry more detail in the remaining time. Using settings both stations already know can leave more time for delivery and acknowledgment.

### Quiet acoustic messages

For a few words across a room, **Matrix may work at lower speaker volume or over greater distance** by spending longer on each word. There is no long training sequence on an ordinary Matrix link. A quiet sustained tone can still be distracting. For nearby colleagues, both the sound level and the time the speaker is active matter. Matrix quiet slots add waiting time without adding transmitted sound.

**Matrix Auto estimates** using the [Acoustic preset](#console-starting-points). Only declared DATA power and spread vary. The entries show **speaker output time for one DATA word**, without Helper or lead-in. For one word followed by one quiet slot, the receiver needs twice the listed time, plus startup and processing.

| Declared power relative to preset | None, direct path | Acoustic worst, 35 ms delay |
|---|---:|---:|
| Reference | 0.512 s | 5.120 s |
| −12 dB | 0.512 s | 5.120 s |
| −18 dB | 1.536 s | 5.120 s |
| −24 dB | 4.096 s | 5.120 s |
| −30 dB | 20.480 s | 40.960 s |

For **Fast**, Generous 10 with Acoustic worst takes about **11.09 s Short** or **92.94 s Bulk** for 64 encoded bytes. Long rates are about 480 and 519 bit/s. Short can save considerable time once Matrix needs many words or repetitions.

The power settings above are model inputs. They give no direct conversion to a volume slider, sound pressure or distance. The cited trials do not compare the two modems at matched loudness or range.

**A practical comparison** uses the same short message on both modems with the speaker and microphone in their intended positions. Lower playback in small steps and note the lowest level that repeatedly delivers the exact message, how long it sounds and how noticeable it is nearby. For a range comparison, hold volume fixed and vary distance. Room noise, echoes and microphone processing can change the result.

### HF, VHF and UHF

- **Weak HF.** With the HF preset, 2 mW is +3.01 dBm. The budget gives 9.01 dB-Hz, about −24.79 dB in 2.4 kHz. Even one Matrix word plus quiet takes 42 min 40 s. If the opening is shorter, a different time, path, antenna or power level may help.
- **VHF or UHF SSB.** At the Matrix preset assumptions the required receive audio can span about 613–3,025 Hz on VHF and 300–3,338 Hz on UHF. A 300–2,700 Hz filter cuts both. Check the actual passband, improve external tuning or change waveform. For Fast start from measured audio SNR and the narrowest defensible spread.
- **EME.** Earth–Moon–Earth loss must include reflection and both antennas. A 186 dB preset is an assumed **net** loss. Check lunar motion, spreading, receive bandwidth and the full travel time. With measured bounds of 10 ms per clock, a 10 ms total region centered on 2.564 s and 70 ms audio lag per station, the ingress interval is 2.539–2.729 s. Use `--clock-sync GPS_10ms-10ms_region-2564ms_offset --audio-error 70ms` only if those bounds hold.
- **Below 9 kHz.** Radiated signal strength and continuous frequency lock matter over long periods. The Sub9 example already needs about 7 h 7 min for one word and quiet. The Console day shortcuts use 117 dB and −94 dBm/Hz, in place of 109 and −89 at night.

### An occasional SSB satellite pass

**The useful window is the part of the pass when both stations have a workable path.** For [urgent traffic](#distress-and-urgent-traffic), a short message to a prepared listener may fit even when a long conversation cannot. The estimates here describe possible links. The cited trials do not establish an on-air satellite contact with either modem.

**LEO broadcast scheduling starts at Self.** [Matrix](docs/matrix-satellite.md#set-a-reception-area) first prices a downlink at the edge of half of the visible ground area and shows any smaller estimate it must use. [Satellite Tunnel Auto](docs/satellite-tunnel.md#automatic-target-schedule) instead uses half the local pass duration as its minimum span. Set **Other** to skip passes where the fixed broadcast misses the selected point or disk. Its location cannot recenter or shorten the transmission.

#### Antennas and link margin

For Matrix LEO and Satellite Tunnel pass planning, [**Gain (dBi) → Auto**](docs/matrix-satellite.md#antenna-gain-and-station-loss) means **0 dBi**. Values through **5 dBi**, including zero and negative gains, model an installed vertical. The planner keeps the selected gain and deducts 3 dB for installation plus up to 12 dB near zenith on each vertical leg. Above 5 dBi it uses net directional gain toward the spacecraft. Matrix **Peer RX gain → Same** follows the uplink setting. The virtual radio uses the same planner.

Matrix satellite starts with **6 dB of reserve** in addition to station losses, 3 dB polarization loss per leg and low-angle loss. The [RS-44 recordings](_ref/satellites/RS-44/20270101-link-budget/README.md) show why even a large predicted margin needs checking at the receiving site. The [Cedar Park study](_ref/satellites/20270101-matrix-admission/README.md) compares different reserves on one week of predicted passes with the installed vertical model.

Scheduled Matrix LEO FSK compares [usable word energy](docs/matrix-satellite.md#word-energy-and-reserve) with the chosen reserve. The planner averages the signal in linear units over each word’s interleaved tones, accounts for the modeled outage and limits the credit for brief peaks. Every word must fit across possible launch times. A weak instant can still be acceptable. Explicit shared C/N₀, visibility and FM capture remain separate requirements. Satellite Tunnel checks the exchanges needed for record recovery.

For Matrix FSK, plan for the complete message to reach the intended omnidirectional receiver. Allow for building entry loss **in addition to** the desired reserve if reception indoors matters. Work forward from actual station output through uplink loss, satellite receiver noise, conversion gain and shared output limiting, then downlink loss and receiver noise. A large ground power setting alone cannot establish the available downlink margin.

**During a supervised test, use the current pass.** Compare measured output with the requested PEP and monitor the return and other users. [Linear LEO Auto](docs/matrix-satellite.md#choosing-tx-power) uses uplink band and transmitter elevation. Estimated transponder demand informs the link budget without changing that request. Follow the [in-pass checks](docs/matrix-satellite.md#power-decisions-during-a-pass). The [one-way transfer rule](docs/security.md#one-way-transfers) applies throughout. Data Pump must never use an answer or its absence to trigger a retry or power increase.

Matrix can trade airtime for sensitivity. A few words may get through with fixed omnidirectional antennas when a higher-rate Fast link needs a directional antenna to achieve enough SNR. Either modem can use either antenna type. Extra gain helps most on the weaker leg. If local noise limits the downlink, better receiving gain or a quieter receiving site can help without adding any load to the spacecraft.

An omni can have a deep null overhead. Actual gain toward the spacecraft, polarization, obstructions and spacecraft attitude vary during a pass. A directional antenna can improve reception and reduce pickup from other directions. On transmit, pointing, sidelobes, feed loss and power together determine how much signal reaches each satellite.

#### Overlapping satellite passbands

An intended contact through one transponder can also reach another. **Incidental pickup and deliberate use are different situations.** The presence of another satellite above the horizon does not by itself make the path unusable. The technical questions are where the signal lands, how strong it is there and whether it interferes with other traffic.

| Inverting linear transponder | Nominal uplink MHz | Nominal downlink MHz | Width |
|---|---:|---:|---:|
| FO-29 | 145.900–146.000 | 435.800–435.900 | 100 kHz |
| RS-44 | 145.935–145.995 | 435.610–435.670 | 60 kHz |
| MO-122 | 145.910–145.940 | 435.810–435.840 | 30 kHz |

Both narrower uplinks fall entirely inside FO-29's nominal uplink. RS-44 and MO-122 share **5 kHz** of uplink, from 145.935 to 145.940 MHz. MO-122's downlink sits inside FO-29's, while RS-44's is separate. These [AMSAT frequency listings](https://www.amsat.org/live-linear-satellites-2/) describe nominal coverage. Actual overlap depends on Doppler, occupied signal width, which transponders are active and the antenna paths to each.

Matrix Satellite defaults to [Auto (Avoid Fragile)](docs/matrix-satellite.md#average-power-courtesy). A possible overlap with a visible AO-7 uplink excludes the proposed transmit window. Incidental FO-29 overlap leaves the waveform at full drive. [FO-29's published SSB/CW restriction](https://www.amsat.org/ans-081-amsat-news-service-bulletins/) still applies.

A faint signal at one ground receiver can be strong at another. Monitoring the return signal and nearby activity can reveal overload, distortion or interference. Lower drive, shorter bursts, a clearer frequency within the intended passband or different pointing can help. A long weak transmission and a brief strong one occupy the shared resource differently.

#### Estimating what will fit

- **Both legs.** Use the downlink power available to the individual signal. For a transparent linear relay with independent noise contributions referred to the same wanted carrier, `1/Rtotal = 1/Rup + 1/Rdown` in linear C/N₀ units. Equal legs give a combined C/N₀ about 3 dB below either leg. Simply adding two path losses omits transponder gain and noise. A measured end-to-end SNR with a known bandwidth is especially useful.
- **Frequency mapping.** These transponders invert the spectrum. LSB up and USB down is a common pairing. The two radios use different dials. Matrix peers still need the same nominal keyed channel and schedule, with external translation accounting for the actual frequencies. A mismatch here can prevent decoding even with a strong return.
- **Motion.** For each leg, `Δf ≈ −f × radial speed / c` with recession positive. Apply the sign of the transponder inversion when combining shifts. Matrix Fixed Doppler handles a constant shift. Changing Doppler may require external tracking. The residual offset and slew over the message determine the search needed. Diffuse spread describes a different effect.
- **Filter edges.** A 352-position Matrix grid with 6.25 Hz spacing and a 1,550 Hz center has tone centers from 450 to 2,643.75 Hz. A 300–2,700 Hz filter leaves 56.25 Hz on the upper side before skirts and tuning error. Check both radios and the relevant transponder passband.
- **Time.** Subtract launch wait, lead-in, switching, propagation, processing and any reply time from the common window. With equal slot duration `T` and `Q` quiet slots, Matrix can fit up to `max(0, floor(remaining seconds / T) − Q)` DATA words. For packed schedules use the actual timing quote. For Fast, compare the entire transfer estimate, including training and termination, with the available window.

## Check reception

### Practical checks for a planned contact

These checks can help isolate problems when time and equipment permit.

- **Peer settings.** A known short test string can confirm matching channel, waveform, coding, clocks, spread and frequency mapping. Key names or public settings are enough for a planning discussion.
- **Receiver capacity.** The full passband, processing speed and memory at each end matter through completion. A return path may have different limits.
- **Audio path.** Blind simulation, a WAV test or an isolated cable can help separate modem behavior from radio faults. Speech processing, noise reduction, squelch and gain changes can distort data. Check headroom, RF DATA power and push-to-talk lead and tail.
- **Delivery.** Compare exact bits or text, physical completion and authentication separately. Signal plots and previews can help diagnose a failed stage. Useful notes include settings, SNR and bandwidth, elapsed time and what the receiver reported.

| Symptom | First check | Useful change |
|---|---|---|
| Rejected or disabled | Read the reason. Is the failure energy, spacing, clock, tracking, memory or band edges? | Correct the declaration or the equipment. Preserve real uncertainty. |
| No energy at RX | Input routing, radio mode, PTT lead, squelch and clipping | Test with known audio and confirm the whole spectrum reaches RX. |
| Energy, no Matrix DATA | Rounded frequency, FEC label, key, epoch, UTC, inversion and offset | Compare both accepted plans. Widen an unjustified narrow timing assumption. |
| Matrix preview never closes | Required quiet count, interference and capture duration | Keep listening through the full scored quiet interval. |
| Fast never locks | Profile, training, selected tier, spread, clocks and passband | Match both schedules. Try a supported more conservative tier at both ends. |
| Fast locks then loses blocks | Fades, overload, tracking, interruptions, thermal or audio dropouts | Reduce drive if clipping, repair the path, try shorter traffic or more protection. |
| Processing falls behind | Backlog over sustained input, available DSP memory and actual backend | Use qualified faster hardware or reduce only measured uncertainty. Retest complete reception. |
| Output incomplete or untrusted | Physical ending, missing blocks, key selection, signature and storage quota | Do not treat it as delivered. Fix the cause and request a repeat. |

**Matrix completion** needs one or two scored quiet slots after DATA. **Fast completion** normally uses a verified terminal. After lock, 45 consecutive observed seconds without lockable activity can end reception. A rolling 90 s window with more than half unconfirmed can also end it, deferred while lock is confirmed. A mostly locked 45 s span clears earlier losses. Only received samples count. EOF, cancellation, backlog and quotas cannot supply missing physical evidence. A physical end can still leave an incomplete or unverified source.

## Matrix settings

The Console applies valid edits automatically. In Developer mode use **Load** after pasting a Link command. Compare the **accepted** settings on both machines. A rejected edit can leave the previous receiver setting in force and block transmission.

A **complete** command supplies all nine inputs in the example below. It starts from the default receive chain, resetting omitted carrier, motion, Doppler, timing, FEC, Helper, hopping, tuned error and IF settings. A **partial** edit merges into the accepted settings. For example, `--path-loss-db 141` alone preserves the rest. A Console preset keeps the selected FEC channel. A complete command without it returns to `0`.

### Link command

This is a Data Pump GUI launch or Console command. The optional executable name is ignored when loading the Console field. The parser accepts `--name value` and `--name=value`. Quote values containing spaces. The command does not execute shell expressions. Commands can contain up to 128 arguments. The ordinary argument text limit is 8,192 bytes, with a separate 16,384-byte limit for the FHSS list.

```sh
./datapump-gui --modem matrix --tx-power 2mW --path-loss-db 140 --noise-dbm-hz -146 --extra-margin-db 3 --shift 30MHz --oscillator crystal --rf-oscillator ic-7100 --spread-preset hf-worst --waveform auto
```

This loads the HF example. Adjust the executable path to the installation. To start the GUI in simulation-only mode use `./datapump-gui --simulation --modem matrix` at launch. Keep `--simulation` out of the Link command field.

Use finite numbers with a decimal point as needed. Numeric intervals below include their endpoints unless positive or otherwise marked. A value passing the parser still has to pass the combination checks. No flag in this table sets the radio's actual RF output or dial.

| Console control | Option | Values and meaning |
|---|---|---|
| TX power | `--tx-power` | Positive W, mW or uW, or signed dBm, e.g. `2mW`, `-30dBm`. Lowercase unit spellings also work. Use `1500W` for 1.5 kW. Declare DATA power for planning, from −300 to +300 dBm. Calibrate the physical output separately. |
| Loss (dB) | `--path-loss-db` | Net loss 0–600 dB. Include antenna gains and system losses consistently. |
| Noise (dBm/Hz) | `--noise-dbm-hz` | Input-referred noise density, −300 to +50 dBm/Hz. |
| Margin (dB) | `--extra-margin-db` | Requested reserve 0–100 dB. |
| RF shift | `--shift` | Signed physical RF translation, up to ±300 GHz. Bare values are Hz. Hz, kHz, MHz, GHz and THz suffixes are accepted. Console displays kHz. |
| Carrier frequency | `--carrier` | `auto` or positive absolute frequency up to 300 GHz with optional units. The audio center is carrier minus RF shift. Check the radio passband and use Sub9 for carriers below 9 kHz. |
| Fixed Doppler | `--doppler` | Radial velocity with units, for example `--doppler "100 knots"`. Default zero. Positive means receding. Use the adjusted dial frequency shown by the plan. Zero shift and Sub9 disable this adjustment. |
| Waveform profile | `--waveform` | `auto` or one of the IDs below. Explicit selection constrains the planner. |
| Baseband osc. | `--oscillator` | Baseband reference ID or `off`. See [Channel declarations](#channel-declarations). |
| Shift osc. | `--rf-oscillator` | RF reference ID, `baseband-clock` for a shared reference, or `off`. See [Channel declarations](#channel-declarations). |
| Doppler / delay | `--spread-preset` | Shared spread preset ID or `none` (`off` is an alias). See [Channel declarations](#channel-declarations). |
| FEC Channels | `--fec-channel` | Default `0`. Enter 1–5 lowercase letters or 1–5 digits, with no mixing. Numbered presets 0–10 and Suggest are available. Leading zeros are significant. Match both peers. |
| FHSS | `--fhss` | `off` (default), `fake-fcc`, `fake-eu`, `fake-list`. These model external RF schedules. The radio or converter performs the actual retuning. |
| FHSS dwell | `--fhss-dwell` | `auto`, `0.4`, `1`, `2`, `4`, `10`, `20`, `40` seconds. |
| Matrix FHSS list | `--fhss-list` | 2–512 distinct RF shifts from 0 through 300 GHz. Use comma, semicolon or newline separators and optional # comments. Select **Fake: List** and Apply list in the GUI. Quote the entire value in a shell. |
| Helper Carrier Power | `--helper-power` | Nonnegative combined power budget in W, or kW, mW, uW with suffix. Default off, zero. FSK power is reserved first. Use `0` to turn off. |
| Helper Carrier Ratio Limit | `--helper-ratio-limit` | 10, 20, 40, 60, 80 or 90 dB. Default 90. Limits remaining Helper power relative to DATA. |
| Helper Carrier Callsign | `--helper-callsign` | Up to 16 printable ASCII characters, including an empty value. |
| Aux only | `--aux-only` | `Off`, `+3dB`, `-3dB`, `-20dB`, `40W`, `4W`, `100mW`, `2mW`. Suppresses Helper pilots and adds auxiliary power to FSK. |

### Editable shortcuts

These lists are conveniences. Use the full ranges above for other values.

| Control | Console choices |
|---|---|
| DATA power | 100, 4, 1 W · 100, 2, 1 mW · 30, 1 uW · Sub9 50 mW · EME 1,500 W |
| Net loss in dB | 60, 90, 120, 130, 140, 150, 170, 180, 200, 220, 250, 270 · Sub9 night 109, day 117 · EME 186 |
| Noise shortcuts, MHz → dBm/Hz | 1.8 → −108, 3.5 → −118, 5.3 → −124, 7 → −127, 10.1 → −132, 14 → −137, 18 → −140, 21 → −143, 24 → −144, 28 → −146, 50 → −153, 144 → −165, 420 → −173 |
| Other noise | Sub9 night −89, day −94, EME −178 dBm/Hz |
| Shift shortcuts in MHz | 0, 0.032, 0.164, 0.169, 0.172, 0.175, 0.177, 0.525, 1, 3.5, 6.7665, 6.7905, 7, 10, 13.5535, 13.56, 13.5635, 14, 26.9685, 27.2685, 28, 30, 40.6645, 40.6925, 144, 169.4235, 169.4485, 450, 5,800 |
| Carrier and fixed motion | Auto or 20 Sub9 shortcuts, `8125 + 0.05 × n` Hz for `n = 0…19`. Motion shortcuts are zero or ±100 knots, mph or kph. |
| IF and tuned error | IF Off, 27, 144, 432 MHz. Tuned error Auto, ±15, ±30 or ±100 Hz. |
| Helper Carrier Power | Off, 1.5 kW, 100, 40, 10, 4, 1 W, 100, 2 or 1 mW |

### Waveform and receiver controls

The IDs below set the nominal rate and spacing. Auto can select compatible timing, copies and holds within the plan. The Console reports the effective settings.

| Waveform ID | Rate | Tone spacing |
|---|---:|---:|
| `6.25` | 6.25 symbols/s | 6.25 Hz |
| `15.625` | 15.625 symbols/s | 15.625 Hz |
| `15.625-31.25` | 15.625 symbols/s | 31.25 Hz |
| `15.625-62.5` | 15.625 symbols/s | 62.5 Hz |
| `15.625/125` | 15.625 symbols/s | 125 Hz |
| `31.25` | 31.25 symbols/s | 31.25 Hz |
| `31.25-62.5` | 31.25 symbols/s | 62.5 Hz |
| `62.5` | 62.5 symbols/s | 62.5 Hz |
| `62.5-125` | 62.5 symbols/s | 125 Hz |
| `sub9` | 0.00025 symbols/s at 20 cells | 0.005 Hz |

**Sub9** uses five positions in 25 mHz. The entire nominal channel must lie strictly between 0 and 9,000 Hz. Allow at most 0.9 Hz combined carrier error and 100 ppm sample-clock error. Use the standard pool, no RF or two-tone hopping, no wide IF and no Helper Carrier or Auxiliary. A specified carrier below 9 kHz takes the Sub9 path in Auto. Use zero shift for the preset. An explicit Sub9 waveform defaults to 8,125 Hz. Only None, Sub9 best or Sub9 moderate fit. Each cell takes 200 s. Auto can use 2, 4, 8, 12, 16 or 20 cells per tone and one or two copies. The fixed 20-cell visit lasts 4,000 s. A 2-cell Auto visit lasts 400 s.

For ordinary audio, keep the entire transmit allocation strictly between 0 and 24 kHz at 48 kHz sampling, then check the much narrower **physical** receive band including error. An IF can move the receive center. Match the on-air allocation, while local audio routing can differ.

| Console or Matrix Modem tab | Choices and scope |
|---|---|
| Frequency position pool | Standard, or HF guarded with 128 positions. Guarded requires 6.25/6.25, at least two copies and experimental two-tone hopping Off. Guarded Helper also needs zero nominal shift. |
| Copies per word | Manual 1, 2, 4, 8, 16, 32 or 64 where compatible. Extended holds use 1, 2 or 4 visits. Auto may choose other supported counts. |
| Cells per tone visit | 1, 2, 4, 8, 16, 32, 64, plus supported long holds. Manual 64-cell visits require the standard 6.25 profile and at most four copies. Sub9 has its own hold. Longer visits must satisfy the selected geometry and workspace bounds. |
| Experimental two-tone mode | Off or 0.4 s two-tone hopping. Requires standard pool, 6.25/6.25 and one cell per tone. Separate from RF FHSS. |
| Quiet slots | 1 (default) or 2. Both peers must match. Allow the complete quiet interval for delivery. No link-command flag. |
| Nominal shift (Hz) | Manual audio offset, default 0, multiples of 10 Hz within the audio allocation. Separate from `--shift`. |
| Address epoch | Matching unsigned 64-bit value, default 0. It selects an address namespace. Scheduled UTC still selects the slot. |
| Lead-in repeats | Wide EME only, Auto, Off or 1–8. Each adds a separate 35-word burst plus configured quiet. |
| Clock sync, Region, Offset | `--clock-sync default` or `--clock-sync GPS_1ms-20ms_region-0ms_offset`. Accuracy is per station, region is total width, offset is propagation time. Each accepts ns, us, ms or s, 0–32,768 s. Default retains broad search except keyed hopping uses a GPS assumption. |
| Audio error | `--audio-error default` or a duration from 0 to 60 s. Default 70 ms of causal lag per station when timing guidance is active. Measure device timing before narrowing it. |
| Radio IF (Hz) | `--if-frequency off` or a positive frequency below the total positive shift. Zero disables it. Use independent IF-radio and converter references. |
| IF radio oscillator | `--if-oscillator` with a reference ID, default `ic-7100`. Applies to the separate IF radio. |
| Tuned RX error (±Hz) | `--rx-tuning-error-hz auto` or 0–3500 Hz. Zero means Auto. A positive bound requires independent RF oscillator, nonzero shift and external tuning throughout DATA and quiet. Use environmental or measured slew. |
| Receive IF | `--receive-if auto`, `ordinary`, `wide-eme` or `wide-eme-coarse`. Wide capture needs the full audio band. Coarse fixes a 3,500 Hz residual and requires an external tuner, independent RF reference, no separate IF radio or explicit tuned residual. |
| Slew override | `--carrier-slew-hz-per-second` measured 0–1000, or `unknown` for offset-only. Alternatively use `--oscillator-environment` and the per-reference environment options in Channel declarations. `--experimental-daily-carrier` is a separate stress model. Choose one whole-link motion declaration. |
| Compute | Default (fastest), CPU only, GPU only. Local processing choice. GPU only requires a supported GPU path. GPU only is unavailable for coded MFSK, which needs CPU scoring even when projection is accelerated. DSP workspace defaults to Auto, 75% available, with 25%, 50%, 75% choices. Check admission on each receiver. |

Manual controls without a flag are local Console or Matrix Modem tab settings. For long holds the standard total-cell catalog per logical tone is 400, 800, 1,600, 3,200, 6,400, 12,800, 16,000, 25,600, 51,200, 102,400, 204,800, 327,680 or 409,600. Divide by the visits to get cells per visit. The manual menu filters for whole, checkpoint-aligned visits of at least 400 cells. Auto also has rolling and wide-offset schedules. Copy, hold and pool selections are coupled. Use the accepted plan when the displayed values differ from manual menus.

### Frequency, timing and hopping

- **Frequency and key.** The nominal carrier is shift plus transmit audio center unless the absolute carrier is specified. Matrix rounds to the nearest multiple of `min(25 Hz, 0.4 × nominal modulation bandwidth)`, tie away from zero. Sub9 uses a 0.010 Hz grid. `8125.004` and `8125.005` resolve to different channels. Compare the displayed rounded carrier, FEC label, key entry, epoch, waveform, copies, hold, hopping and quiet count. Tuning corrections leave the nominal channel unchanged. Avoid reusing a key, epoch and scheduled address.
- **Time.** Default blind UTC acquisition allows roughly ±6 s for combined clock, travel and timestamp error. Budget the wait to the next opening on the resolved UTC calendar. Non-hopping periods include 1.536, 2, 2.048, 2.560 and 3.072 s. For example, three copies at 31.25 symbols/s can use 3.072 s. Packed openings may be uneven. For explicit guidance let `C` be each station's UTC error, `R` total travel-time range, `D` center delay and `A` each audio lag. With `H = 2C + R/2`, ingress lag is `[D−H, D+H+2A]`. A timestamped sample with uncertainty `U` uses `[D−H−U, D+H+U+A]`. The central 12 s are searched if the range is wider. Audio error alone leaves unassisted search broad. A disciplined RF reference alone says nothing about UTC.
- **IF and tuning.** At 5.8 GHz with a 144 MHz IF, budget the IF radio at 144 MHz and converter at 5.656 GHz. Add their worst-case offsets and motion. With 1 ppm and 0.0001 ppm respectively the RF error can reach about 144.57 Hz. A tuned bound shortens the search only while actual external tuning maintains it. A restart can invalidate it.
- **FHSS.** Match mode, ordered list and resolved dwell. RF hopping excludes Sub9 and experimental two-tone hopping. Named sets are illustrative. The external radio must actually retune at the scheduled times. The largest converter excursion matters. Auto uses 0.4 s from 800 MHz upward. Below that it favors a long sub-40 s dwell splitting a word when the model's observer-to-receiver time ratio exceeds one. Otherwise it minimizes mean scheduled word time, preferring longer dwell on ties. Allow for retune guards. A whole tone must fit where guards apply. The keyed hopping default assumes 10 ms per clock, zero region and zero offset. Check it before use.

### Messages and local operation

- **Public Amateur** uses a known waveform key. Text up to **64 UTF-8 bytes** uses prefix coding, ten-bit words and final one padding. `t` becomes `0101111111`. Raw bits accept **1–890** bits with whitespace for grouping and zero padding. Raw words can also look like text. Check the bits when it matters.
- **Private keyfile** requires the same named entry at both stations for longer text or any attachment. Text and one file each have a 4 MiB limit. File mode sends the filename and an XZ stream with CRC64. Matrix adds no message authentication tag. An intact archive does not identify its sender. Check the estimated duration. Even 1 MiB after compression costs about 4.97 days of DATA at 0.512 s/word.
- **Audio.** Live audio, isolated Live duplex audio or Simulation. Choose device and TX volume locally. Default 100%, shared volume steps as in [Fast controls](#console-operation-and-test-controls). Ordinary playback uses normalized 0.7 drive. Radio calibrated mode needs measured FSK power, cover (initially zero) and PEP reference (initially 100 W). Respect peak headroom for the whole composite. Transmit noise continues until stopped.
- **Helper Carrier.** With Aux only Off, available Helper power is bounded by `min(max(combined budget − DATA, 0), DATA × 10^(ratio limit/10))` in watts. The low pilot and auxiliary are 3 and 9 dB below the high pilot. Aux only suppresses pilots and adds the selected auxiliary level to DATA. A blank callsign allows a time record. A received callsign is unauthenticated.
- **Developer Helper.** Separate experimental guarded transmit, calibrated live transmit and receiver assistance for simulation or live operation. Start off. Initial high pilot +20 dB, lead 0.64 s, tail 0, auxiliary 0 dB and stray limit −30 dB. Inspect calibration and protected bands before considering transmission.
- **Simulation.** Declared follows the link. Declared · Radio restart tests broader uncertainty. Stationary control and Manual isolate effects. Use Blind UTC acquisition to test reception. Aligned diagnostic supplies timing. Manual channel choices are Flat, Two-ray, Gaussian rays and Bounded rays. Block E/N₀ −40…100 dB, arrival 0…60 s, clock ±1,000 ppm, width 0…100 Hz, delay 0…500 ms. Sub9 caps width at 0.005 Hz and delay at 0.05 ms. Actual carrier offset must lie within the search. Actual drift and the receiver's drift trials are different inputs.
- **Diagnostic search.** Automatic, Coarse, Fine phase acquire (one cell, 0–20,000 ms start window) or Carrier trajectories (extended hold, positive radius). Ordinary manual radius 0–31.25 Hz, up to 593.75 Hz for wide-guard coded MFSK. Clock trial 0–1,000 ppm, drift trial 0–1 Hz/s. Clock trials need blind acquisition. Energy aperture 1–16 bins per side, up to 19 for coded MFSK. Optional covariance width 0–100 Hz and delay 0–500 ms.
- **Observe.** Scope Auto, Captured I/Q, Decoded tones or Transmit output. Compare the received decision and exact words. Keep the channel quiet even if **Cancel quiet wait** becomes available. Use **Save file** only after the XZ check and select a new destination.

## Channel declarations

### Spread and motion

**Doppler / delay** describes dispersion around the carrier. Common frequency shift from radial motion is separate. Measure or estimate residual carrier offset and rate after radio tuning. Delay here is maximum differential path delay. Use Clock sync for travel time. The planners use width 2σ in Hz for diffuse spread. These scenarios need checking against your station measurements.

| Console declaration | ID | Width Hz | Delay ms |
|---|---|---:|---:|
| None | `none` | 0 | 0 |
| Sub9 best | `sub9-best` | 0.001 | 0.005 |
| Sub9 moderate | `sub9-moderate` | 0.005 | 0.05 |
| Sub9 worst | `sub9-worst` | 0.05 | 5 |
| HF best | `hf-best` | 0.1 | 0.5 |
| HF typical | `hf-midlatitude-moderate` | 0.5 | 1 |
| HF common | `ft8-disturbed` | 1 | 2 |
| HF moderate | `hf-moderate` | 10 | 6 |
| HF worst | `hf-worst` | 30 | 7 |
| Aurora best | `aurora-best` | 10 | 3 |
| Aurora worst | `aurora-worst` | 55 | 11 |
| EME focused | `eme-focused` | 6 | 0.5 |
| Acoustic worst | `acoustic-worst` | 0.5 | 35 |

Matrix Console offers all these declarations. Use `--spread-preset ID` in its link command. Sub9 waveforms require None, Sub9 best or Sub9 moderate. Fast Console offers None only for Audio cable, None and HF best for FM, and the full list for SSB and acoustic. Fast CLI accepts numeric `--delay-ms`, `--doppler-hz` and `--spread-margin`. For numeric input, cable requires both zero and FM allows at most 0.1 Hz and 0.5 ms. The margin multiplies the declared bounds by 1–3, default 1. Numeric validation allows 0–1000 ms and 0–1000 Hz before waveform-specific admission. Many combinations are rejected.

For ordinary Matrix geometry, tone spacing must be at least twice the width and tone duration at least four times the delay. A 7 ms delay requires at least 28 ms per tone. Fast also checks waveform-specific tracking, timing, energy and processing limits. A larger declared spread can force a slower waveform or reject the plan. Select the smallest bound supported by measurements plus a defensible reserve.

Matrix **Fixed Doppler** accepts a signed speed in `c`, `knots`, `mph`, `kph` or a frequency change in `%` through `--doppler`. Absolute speed must be below light speed and a percentage must exceed −100% with a representable velocity. Positive speed means receding. The radio dial adjustment uses the frequency ratio √((1−v/c)/(1+v/c)). A reflected path needs its effective radial velocity supplied by the operator. Zero RF shift and Sub9 disable this adjustment. The spread preset remains independent.

### Oscillators

Baseband describes the audio/sample clock. Shift or RF oscillator describes the physical converter or radio reference at the declared RF shift. Matrix uses `--oscillator` and `--rf-oscillator`. Fast exposes the corresponding Console declarations. Its standalone CLI uses the selected profile and numeric spread options without these oscillator switches. A shared reference uses `baseband-clock` for RF. Both modems offer `off` for an ideal reference.

| ID | Console reference | Pairwise bound ppm | Illustrative phase diffusion °/√s |
|---|---|---:|---:|
| `crystal` | Free-running crystal | 100 | 0.5 |
| `cb-ssb` | CB SSB / ATS Mini V4 SSB | 40 | 0.5 |
| `ic-7100` | IC-7100 | 1 | 0.05 |
| `gpsdo-xo` | GPSDO hobbyist XO | 0.0001 | 0.5 |
| `gpsdo-tcxo` | GPSDO TCXO | 0.0001 | 0.05 |
| `gpsdo-ocxo` | GPSDO OCXO | 0.0001 | 0.005 |

CB SSB and IC-7100 are RF-only choices. The IC-7100 figure sums two ±0.5 ppm radio specifications. GPSDO figures assume verified lock and adequate observation time. The phase values are simulation assumptions. Outside verified lock, Matrix models the GPSDO XO, TCXO and OCXO at 0.5, 0.2 and 0.1 ppm respectively. A 1 ppm pairwise bound at 450 MHz is 450 Hz. The baseband contribution scales with audio frequency. RF contribution scales with the physical shift. Independent errors can add in the worst case. Tune the radio to keep the entire signal in its audio passband.

Matrix also declares oscillator motion. `--oscillator-environment` accepts `auto`, `steady-room`, `indoor-hvac`, `rapid-thermal`, `verified-lock` or `offset-only`. Auto uses verified lock for GPSDO references and indoor operation for others. Use verified lock only with evidence. Other references fall back to indoor operation when it is selected. Offset only omits environmental slew and applies to the whole link.

Separate `--baseband-oscillator-environment` and `--rf-oscillator-environment` overrides allow different conditions. Offset only cannot be assigned separately. For a measured whole-link bound use `--carrier-slew-hz-per-second` from 0 to 1000 Hz/s. It conflicts with separate environment overrides and experimental daily motion. Reserve the latter for stress tests.

The Matrix environmental model applies a fraction of the pairwise error bound over a time interval. For example, IC-7100 indoor operation uses 24% in 60 s, giving `14 MHz × 1 ppm × 0.24 / 60 = 0.056 Hz/s` before the baseband contribution.

| Matrix reference | Steady room | Indoor HVAC | Rapid thermal | Verified lock |
|---|---:|---:|---:|---:|
| Crystal | 1% / 300 s | 4% / 300 s | 20% / 300 s | Indoor |
| CB SSB | 2% / 300 s | 10% / 300 s | 20% / 300 s | Indoor |
| IC-7100 | 30% / 300 s | 24% / 60 s | 100% / 60 s | Indoor |
| GPSDO XO | 3% / 30 s | 30% / 30 s | 100% / 25 s | 100% / 1 s |
| GPSDO TCXO | 6% / 30 s | 60% / 30 s | 100% / 10 s | 100% / 2 s |
| GPSDO OCXO | 6% / 30 s | 60% / 30 s | 100% / 10 s | 100% / 10 s |

Fast **Search margin** defaults to 1× and accepts 1–3×. Its Console also offers **Selective AM** None or Slow, Fast, Each at 1, 5, 10, 25 or 65%. Slow varies at 0.1 Hz and Fast at 1 Hz. Each applies both. Selection can extend training. Injection is confined to simulation or explicit loopback. Choose None for ordinary live audio. Fast **Shift frequency** accepts 0–100 GHz in Hz, with 0, 30 MHz, 54 MHz, 450 MHz and 5.8 GHz shortcuts. It describes the RF reference and does not tune the radio.

For Fast Console radio profiles, the external tuning allowance in Hz is `shift × relative ppm × margin / 1,000,000`. SSB audio correction covers at most ±60 Hz. FM assumes external tuning. The tuned radio model clears the RF shift and resets the internal margin to 1×. At 54 MHz and 1 ppm, plan for ±54 Hz. At 450 MHz the physical allowance is ±450 Hz even if the modem sees tuned audio. Verify the entire received band. This handling differs from applying `--spread-margin` to numeric CLI spread.

## Fast settings

### Channel and Expected

Choose the actual audio path. The Expected SNR is received signal power divided by noise power in the **reference band** below. It is a declaration used to choose and check the waveform. It is set in advance. Set the same profile, Expected and spread at both stations. Check the resolved waveform before sending.

| Console Channel profile | CLI `--profile` | Reference band | Tested SNR | CLI Auto SNR range |
|---|---|---|---:|---:|
| Audio cable | `wire` | 350–17,800 Hz, 17.45 kHz | 70 dB | 25 to 70 dB |
| IC-7100 SSB · 2.4 kHz | `ssb` | 300–2,700 Hz, 2.4 kHz | 62 dB | −20 to 62 dB |
| IC-7100 FM · voice band | `fm` | 300–2,700 Hz, 2.4 kHz | 62 dB | −30 to 62 dB |
| Speakers / microphone | `acoustic` | 500–18,000 Hz, 17.5 kHz | 25 dB | −27 to 30 dB |
| Speakers / mic · short | `acoustic-short` | 500–18,000 Hz, 17.5 kHz | 22 dB | −27 to 30 dB |

Fast CLI syntax is `--option value`, with a space. Supply each option at most once. The CLI defaults to `wire`. Omitting `--expected-snr` with no spread or special mode starts from the channel's capacity profile. Nonzero spread can invoke Auto at the Tested value. Explicit cable APSK supplies 70 dB and explicit 125 Hz FSK defaults to 22 dB if omitted. Use the reference band of the selected profile. The fresh GUI opens Short acoustic. Existing saved settings can differ. The CLI help still lists older SSB/FM bounds. The numeric Auto resolver uses the ranges above. Explicit FSK and fixed APSK bypass that resolver and check their own signal floors. An accepted number alone does not ensure a usable waveform.

| Console Expected | Meaning and CLI equivalent |
|---|---|
| Manual | Retain current waveform and normally clear the SNR assumption. Omit `--expected-snr` and specify the waveform explicitly. Fixed cable APSK retains its required SNR. |
| Auto: Tested | Restore the channel's reference waveform and SNR. Use `--expected-snr` with the Tested value above and equivalent receiver assumptions where available. |
| Auto: Baseline Generous | Reserve additional noise and frequency-response margin around the Tested reference. May choose a different waveform. No direct CLI Generous flag. |
| Auto: Generous | Select a lower named SNR and apply the profile's additional bandwidth allowance. No direct CLI Generous flag. Save the exact Console configuration. Disabled choices fail admission. |

The full Generous menus use 10 dB steps down to −30. SSB starts at 60, FM at 40 and both acoustic profiles at 20. Cable starts at 60 and **skips 30**. See [admission by spread](#fast-admission-by-spread) for enabled subsets. The CLI numerical intervals are separate. For identical Generous behavior use matching Console selections at both ends.

### Waveform controls

| Console control | CLI | Values and limits |
|---|---|---|
| Symbol rate | `--symbol-rate HZ` | Auto restores waveform timing. Explicit single-carrier rate retains coding and constellation. Normally ≥64 symbols/s, with qualified compact stationary exceptions. Rate must fit the passband and sample rate. FSK has fixed timing. OFDM uses FFT size instead. |
| Modulation / QAM | `--qam N` | Square QAM orders 4, 16, 64, 256, 1,024, 4,096, 16,384, 65,536, 262,144, 1,048,576, 4,194,304. Higher orders need sufficient SNR. Explicit choices still pass receiver screens. |
| Cable APSK | `--cable-apsk` | Fixed 24-bit single-carrier APSK, LDPC 5/6. Audio cable only, at least 70 dB reference SNR. Conflicts with waveform overrides. Match both ends. |
| FSK constellation | `--fsk-mode ID` | See [FSK catalog](#fsk-catalog) for the three usable direct IDs and the parallel-bank limitation. Conflicts with `--qam`. Forces LDPC 1/2 and depth 1 for explicit CLI selection. Acoustic Bulk's 32-bank GUI schedule can use depth up to 4. |
| Inner error correction | `--code-rate RATE` | 1/2, 2/3, 3/4, 7/9, 5/6, 6/7, 8/9, 9/10. 5/6 is cable single-carrier only. 6/7 requires dense cable single-carrier. Short LDPC frames admit 1/2, 2/3, 3/4. FSK fixes 1/2. |
| Interleave depth | `--interleave N` | 1–16 LDPC blocks. GUI normally offers 1, 2, 4, 8, 16. Short acoustic offers all integers 1–16 subject to format checks. Cable/radio base 4 except compact SSB 1, acoustic Bulk 8 and Short 1. Resolved presets may differ. Deeper interleaving can spread interruptions across blocks. |
| Interleaved Reed–Solomon | No `--rs` flag | Outer protection follows the profile. The ordinary display says approximately 0.3%. Small frames show a parity-byte count. |
| OFDM | No single CLI policy switch | Auto permits supported multicarrier QAM or parallel FSK. Force Disable selects a supported single-carrier waveform. CLI `--qam` alone does not force single carrier. Verify the resolved format. |
| Pure ciphertext keystream | No flag | Enabled. Force Disabled is unavailable. The outer stream masks coded symbols. Source confidentiality depends on Security. |
| Line coding | No flag | Auto or Arbitrary. None is unavailable. |
| Differential encoding | No flag | Auto or Force Enabled. Both keep differential encoding active for normal Console operation. |
| Timing marker | No flag | Auto or Sync Words. |
| Preamble / Terminator marker | No flag | Symbols. Noise is unavailable. |

### FSK catalog

| FSK ID | Geometry | Profile and selection |
|---|---|---|
| `4-31.25spacing_31.25rate-FSK` | 4 tones, 31.25 Hz spacing, 31.25 symbols/s | All |
| `2-62.5spacing_31.25rate-FSK` | 2 tones, 62.5 Hz spacing, 31.25 symbols/s | All |
| `2-125spacing_15.625rate-FSK` | 2 tones, 125 Hz spacing, 15.625 symbols/s | SSB and acoustic, 48 kHz |
| `2-125spacing_15.625rate-32bank-FSK` | 32 parallel binary pairs | Acoustic, 48 kHz, use Auto |
| `2-125spacing_15.625rate-4bank-FSK` | 4 parallel binary pairs | SSB, 48 kHz, use Auto |
| `2-125spacing_15.625rate-8bank-FSK` | 8 parallel binary pairs | SSB, 48 kHz, use Auto |

**CLI check for this build.** The first three IDs worked with `--fsk-mode` in SSB checks. Supplying any of the last three directly returned `Unknown Fast FSK mode` on the tested build, even though the native catalog contains them. Use Auto and check `fsk_mode` and `fsk_groups` in the output. A returned waveform name is not always a usable command argument.

These offline examples resolved to **32, 4 and 8 pairs**, respectively. They illustrate specific declarations. Use only measurements applicable to your path, and accept a different result or rejection if the real conditions differ.

```sh
pump fast-info --profile acoustic --expected-snr 25 --doppler-hz 30 --delay-ms 7 --estimate-bytes 64 --json
pump fast-info --profile ssb --expected-snr 62 --doppler-hz 30 --delay-ms 7 --estimate-bytes 64 --json
pump fast-info --profile ssb --expected-snr 62 --doppler-hz 2 --delay-ms 1 --estimate-bytes 64 --json
```

Single-group acoustic FSK has a fixed 4,000 Hz carrier. Parallel banks have fixed frequency layouts. Do not override the carrier or symbol rate of a bank. Nonzero spread can make otherwise valid modes inadmissible at the declared SNR.

**FSK admission.** Use the following bounds after margin, with the channel caps above. These are upper screens. Acquisition, signal level, clock and phase limits can still reject a candidate.

| Family | Width / delay limits and additional checks |
|---|---|
| 31.25 symbols/s | Moving 4-FSK up to 1 Hz / 2 ms. Binary can extend to 10 Hz / 6 ms for radio, 30 Hz / 7 ms for moving acoustic, or 55 Hz / 11 ms in the Short diffuse branch above 30 Hz. |
| 31.25 symbols/s timing | Tone duration must exceed delay and spacing must exceed width. Carrier ≥1 kHz, inner search bounded by 1,000 ppm and 4 Hz. Extended acoustic operation needs about 100 ppm or better. |
| 125 Hz pair or 32/4 banks | Up to 66 Hz / 13.2 ms. Fixed 48 kHz tuned audio, up to 120 ppm. |
| 125 Hz, 8 SSB banks | Up to 8 Hz / 2.4 ms. Same rate and clock restrictions. |

The 31.25/s FSK timing screen requires 40.5 dB-Hz. Extended binary operation with a declared Expected SNR needs at least 20 dB on radio, 25 dB on Bulk or 22 dB on Short. For 125 Hz modes, use tuned, unshifted audio and at most 0.6°/√s phase diffusion after margin. Keep Selective AM off for FSK.

For 125 Hz FSK on SSB and Short, compare `C/N₀ − 10 log10(312.5 × pairs)` to the detector's per-pair floor. One pair needs 12 dB, reduced to 7.4 dB for positive Doppler when width and delay after margin and a further 1.2× allowance fit 12 Hz and 3.6 ms. Ordinary banks need 14 dB. The special multiple-observation schedule uses 5.24 dB. Bulk uses a 22 dB minimum over 17.5 kHz. All still require a compatible receiver.

### Advanced CLI geometry

| Flag | Accepted values and limits |
|---|---|
| `--sample-rate` | 44,100–192,000 Hz, default 48,000. OFDM and parallel FSK require 48,000 Hz. Match nominal processing rate. Hardware device rates can differ through local conversion. |
| `--symbol-rate` | 1 through sample rate divided by 2.49 (2.32 for dense cable), subject to band limits. Coherent QAM normally ≥64, with supported stationary compact 4-QAM exceptions at 31.25 or 15.625. FSK timing is fixed. |
| `--carrier` | Single-carrier center in Hz. The entire occupied band must fit from 50 Hz through 0.45 × sample rate. Radio FSK tones must fit 300–2,700 Hz. |
| `--rolloff` | Root-raised-cosine rolloff 0.02–0.5. |
| `--amplitude` | Greater than 0 through 0.8, normalized output. Adjust physical TX level to avoid clipping. |
| `--marker-spacing` | 1–16 physical intervals. 64 only for dense single-carrier cable. SSB capacity requires 1. |
| `--pilot-spacing` | 16–1,024 data symbols per pilot group, single-carrier only. |
| `--ofdm-fft` | 2,048, 4,096, 8,192, 16,384 or 32,768. The special 768 transform is for fixed moving acoustic 4-QAM only. Changes symbol duration. |
| `--ofdm-equalizer-memory` | Local receiver memory in samples, normally 256 through FFT size. Fixed geometries impose tighter limits. Peers can differ if each admits the waveform. |
| `--ofdm-low`, `--ofdm-high` | Band edges in Hz, 100–20,000, high above low. Normally ≥1,000 Hz wide and ≥512 active bins. Narrow cable 4-QAM 1/2 with 32,768 FFT and 4,096 memory can go below 1 kHz. Short radio and moving acoustic schedules have special bin rules. |
| `--ofdm-pilots` | Pilot stride 2–32. Fixed moving and long-delay geometries restrict it further. |

At the automatic 70 dB cable point, explicit modulation, coding, timing, OFDM or amplitude overrides start instead from 22-bit cable QAM. The fixed APSK switch rejects waveform overrides. OFDM flags require a supported OFDM profile. Single-carrier timing flags conflict with OFDM. The ordinary acoustic OFDM base geometry uses 32,768 FFT, 4,096 receiver samples, stride 16 and 500–18,000 Hz. Short acoustic starts at 8,192 FFT and 512 receiver samples. Resolved presets can select other geometries. The 768-point moving format fixes the 500–18,000 Hz band, pilot stride 2 and its delay support. A manual edit can change the wire format or force a longer LDPC frame. Verify both peers' `fast-info` output.

### Security and operation

| Console / action | CLI |
|---|---|
| AMATEUR zeros | Default for public text. Explicit `--amateur-zeros` or `--no-encryption`. Public and unauthenticated. |
| Private keyfile | `--keyfile keys.bin --key-name NAME`. Encryption and authentication. `--encrypt` requires a keyfile. `--pad PATH` supplies an external pad for a compatible private keyring. |
| AMATEUR authentication keyfile | `--amateur-keyfile KEY`. Signs or verifies with the trusted key. Text up to 128 original bytes uses a MAC and requires the shared private bundle. Longer text and all attachments require signatures. A trusted `.pub` file can verify these. No secrecy. |
| Generate keyfile | `pump fast-keygen --output keys.bin`. Add `--amateur-authentication` for an AMATEUR signing bundle and matching .pub. Private encryption keyrings also accept `--device` and `--pad`. |
| Message / Attach file | `fast-tx --text TEXT` (up to 32,768 UTF-8 bytes) or `--input FILE`, exactly one. Files require private encryption or AMATEUR authentication. |
| Transmit / Save selected | `fast-tx --output WAV` or `--device DEVICE`. `fast-rx --input WAV [--epoch N] [--save FILE]` or `fast-listen --device DEVICE [--seconds N] [--save FILE]`. |
| Audio device / output routing | `--device DEVICE`, `--mono` left (default), `--right-mono`, or `--stereo`. Routing is local. Exclusive and TX volume are Console controls. |
| Receive storage | `--quota-mb N` sets 1–256 MiB, default 256. Save explicitly. Monitor [physical completion](#check-reception) and source integrity separately. |
| Tape time (UTC) | Record the exact live TX UTC Unix second and supply nonzero `--epoch N` to `fast-rx` for recordings without metadata. Native Fast WAV includes a separate random identifier read automatically. Console format is YYYY-MM-DD N, seconds since midnight. Mark tape and Receive time are Developer controls. Treat public timestamps as untrusted. |
| Simulation and Live loopback | Console-only test modes. Choose noise, simulated link budget and selective fading there. Live audio sends clean output. Neither mode measures a live link's declared Expected SNR. |

Private and AMATEUR credentials cannot be combined. Match the named private key and waveform at both ends. Protect private bundles and use trusted verification keys. Public file transfer availability in the GUI depends on profile and security mode.

Use `pump fast-info --help` to list syntax and `pump fast-info --profile ssb --expected-snr 62 --json` to inspect the selected waveform. Add matching `--delay-ms`, `--doppler-hz` and `--spread-margin` on both ends when relevant. `--estimate-bytes N` takes the encoded byte count. Supply `--estimate-original-bytes N` for the original size, otherwise the encoded count is used for both. Include `--amateur-keyfile KEY` to estimate signing and `--estimate-attachment` for a file. `estimated_source_bps` uses the original byte count when supplied. `fast-info` does not require a key. `--json` emits machine-readable results. Use the same waveform options for transmit and receive.

### Offline check

With `pump` on the executable path, use a new local WAV filename. The first command estimates `Hello` at 60 XZ bytes. The second writes the WAV and the third reads it. These commands do not key a radio.

```sh
pump fast-info --profile ssb --expected-snr 62 --estimate-bytes 60 --estimate-original-bytes 5 --json
pump fast-tx --profile ssb --expected-snr 62 --text "Hello" --output hello.wav
pump fast-rx --profile ssb --expected-snr 62 --input hello.wav --json
```

Expect `complete=true`, `physical_complete=true`, five source bytes and `authenticated=false` on reception. The checksum detects corruption. The CLI refuses `--save` for this unauthenticated reception. Use an authenticated transfer and a fresh output path to save bytes.

**Signed file check.** On one machine in a new local directory, use a harmless file named `bulletin.txt`. Generate a test signing bundle once. The receiver uses its public verification file. Keep the private file local. For a real exchange verify the sender's public key independently.

```sh
pump fast-keygen --output sender.key --amateur-authentication
pump fast-tx --profile ssb --expected-snr 62 --amateur-keyfile sender.key --input bulletin.txt --output bulletin.wav --json
pump fast-rx --profile ssb --expected-snr 62 --amateur-keyfile sender.key.pub --input bulletin.wav --save received.txt --json
```

For the 12 bytes `meet at noon` with no newline, the WAV estimate is 61.02 s. Verify `authenticated=true`, `physical_complete=true`, `complete=true` and compare the saved file byte for byte. A short attachment exercises signatures even where short text would use a MAC.

For a spread-aware configuration check, run the following on both hosts. For a matching transfer, repeat its profile, Expected SNR and spread options on `fast-tx` and `fast-rx`.

```sh
pump fast-info --profile ssb --expected-snr 30 --doppler-hz 0.1 --delay-ms 0.5 --spread-margin 1 --estimate-bytes 64 --json
```

The CLI provides no radio PTT or CAT control. Monitor acquisition, waveform and constellation in the Console. A clean constellation after lock is useful evidence. Check verified completion and authentication separately.

### Console operation and test controls

| Console control | Use |
|---|---|
| TX volume | Local output gain. Default 100%. Choices in percent are 0.01, 0.1, 0.5, 1, 2, 3, 4, 5, 10, 20, 30, 40, 50, 60, 70, 75, 80, 85, 90, 95, 100, 105, 110, 115, 125, 150, 175. Reduce gain if the audio path clips. |
| Exclusive | Local device access where supported. Shared TX · Exclusive RX uses system defaults with exclusive input. Shared playback may mix other applications. |
| Mode | Live audio, Simulation or Live loopback test. Simulation uses the modeled channel. Live loopback sends to real audio output and receives from physical input. |
| Link budget | Simulation only. Manual, Audio cable · Headphones 95%, Mic 19%, or Speakers / mic · 95% output, 32% input. Manual permits 10⁻⁹–10⁹ W, 0–300 dB loss, −250…0 dBm/Hz or noise Off. Initial manual values 40 W, 130 dB and −174 dBm/Hz. Other shortcuts are 150 kW and 180 dB. |
| Noise spectrum | Flat, Audio cable, or Speakers and microphone. Applies in simulation. |
| Selective AM | None, Slow, Fast or Each at 1%, 5%, 10%, 25% or 65% depth. Slow is 0.1 Hz and Fast 1 Hz. Use None for ordinary Live audio. |
| Add Expected SNR noise | Adds flat test noise in Simulation or Live loopback. Manual has no named Expected SNR. |
| Test suite | All spreads, all spreads and Expected profiles, or all spreads, Expected profiles and channel profiles. Cases can be slow. Use the test log and compare the recovered content. |
| QR brightness | Normal, Dim, Dark or Off. Local display only. |
| Waveform, waterfall, constellation | Inspect clipping, occupied band and acquisition. The constellation view shows fitted symbols after tracking. Signals and Files in memory contain received results. Save explicitly. |

Simulation link budget, noise, Selective AM, hardware exclusivity, volume, test suites and display controls have no equivalent in the Fast CLI. The CLI's spread declarations still affect receiver settings. It has no live channel negotiation. `--seconds N` limits the live session in whole seconds and cancels it on expiry. Zero leaves the session running until completion or interruption.

## Evidence and limits

**Accepted** means the combination passed a software check. **Predicted** means a model returned an estimate. **Observed** means a specific receiver, channel and payload actually produced the result. The kind of test matters when applying a result to another path.

### What has actually worked

| Observation | Result | Boundary of the evidence |
|---|---|---|
| Matrix native CPU, flat or 0.5 Hz / 1 ms diffuse | At 20.5 dB-Hz, one copy closed 4/4 on each channel. At 20 dB-Hz, two copies closed 8/8 on each. | Fixed one-cell waveform, ±3.125 Hz search, 0.371 s arrival inside a 0.42 s window, eight possible addresses, DATA and scored quiet. |
| Matrix native CPU, 10 Hz / 6 ms diffuse | At 19.2 dB-Hz, eight copies closed 8/8. | ±12.5 Hz search, 9.8 Hz offset, 0.04 Hz/s drift. Even 8/8 leaves a one-sided 95% lower bound of only 68.8% for this fixture. |
| Matrix VHF preset, simulated at modeled reserve | Two words recovered on propagation draw 17155. Acquisition failed on 17157. | Same 40 W, 200 dB, HF best declaration. One fade can erase a nominal margin. |
| Matrix acoustic simulation at 3.29 dB-Hz | Recovered DATA and scored quiet with both None and Acoustic worst. | 96 dB additional modeled attenuation, four copies, 16 cells per tone and 327.68 s of DATA. This measured neither sound pressure nor physical range. |
| Fast SSB, modeled radio audio | Of 156 named tier/spread cases, 108 were admitted and recovered authenticated content with verified terminal. 48 were disabled. | One edge of the ±54 Hz aperture per admitted case. A separate HF best test recovered 2,200 bytes at both signs with a two-second DATA mute. |
| Fast stationary SSB waveform, physical ALC257 audio cable | 524,288 authenticated bytes in 366.00 s of sampled input, **11.46 kbit/s**, including a three-second mute. | 1024-QAM OFDM, 8/9 code. The 13.06 kbit/s steady estimate omits short-transfer costs. The cable did not traverse an RF transceiver. |
| Fast SSB, physical headphone-to-input loopback | Exact authenticated `fox` and verified terminal after 78.175 s. | Software added +54 Hz. This checks local PCM acquisition with that offset. |

These observations come from the project's recorded trials. The planner sweeps in this guide did not repeat the trials. The two [offline examples](#offline-check) were checked locally using the native WAV transmitter and receiver, including a byte comparison of the signed file. No table establishes a universal receiver sensitivity, a satellite contact, or sustained real-time operation on an arbitrary computer.

### Reproducing a result

1. Useful records include software revision, accepted link or profile, original size, encoded words or bytes, assumptions and any limiting failure.
2. The [Matrix calculation](#reproducing-the-matrix-estimates) and [Fast offline check](#offline-check) give reproducible inputs. For a Console-only mode, compare the actual Console readouts on both ends. Testing either side of a decision boundary can explain a rejection.
3. A reliability estimate benefits from total time, recovered content and completion under representative conditions, along with the number of independent channel draws, failures, search scope and confidence bound. Replaying a single path measures repeatability.

**Source map for maintainers.** The reference above is self-contained. These locations identify the implementation and recorded evidence at the revision on the cover.

| Topic | Project locations |
|---|---|
| Matrix controls, launch grammar and validators | `src/gui/matrix/controller.cpp`, `src/gui/launch_command.cpp`, `src/matrix/modem.cpp`, `include/datapump/matrix/modem.hpp` |
| Matrix Auto, timing and source format | `src/matrix/link_plan.cpp`, `include/datapump/clock_sync.hpp`, `include/datapump/matrix/message.hpp`, `docs/matrix-modem.md` under “Configure from the link budget” and “Preferred FSK rates in Auto” |
| Fast profiles, CLI and Auto | `src/gui/fast/controller.cpp`, `src/fast/cli.cpp`, `src/fast/profile.cpp`, `src/fast/preset.cpp`, `src/fast/ssb_receiver.cpp` |
| Propagation and simulation | `include/datapump/tuning.hpp`, `src/tuning.cpp`, `src/tuning_presets.cpp`, `src/matrix/simulation.cpp`, `src/fast/simulation.cpp`, `docs/channel-models.md` |
| Observations and completion | `docs/matrix-modem.md` around the eight-ordinal trials, VHF example and Acoustic - All Spreads, `docs/validation.md` under Fast SSB, `docs/fast-mode.md` under physical completion and bounded storage |
| Satellite antennas and shared transponders | `_ref/satellite/Astra-6.3/antennas-and-local-channel.md`, `_ref/satellite/Astra-6.3/link-and-coexistence.md` |

For a newer build, recheck the parser, validators, preset selections and actual message estimates together. Treat a conflicting help string as a reason to verify the build before advising either station.
